<#
.SYNOPSIS
Build PocketOS with an existing ESP-IDF 6.1.1 installation on Windows.
.DESCRIPTION
Pass installation paths explicitly, or run from the selected IDF environment.
Only build/reconfigure actions are supported. Caches and logs stay in the
selected build output directory.
.PARAMETER BuildDirectory
Optional generated-output directory. Use a path without spaces with USB 1.7.0:
its generated linker fragment encounters an ESP-IDF path-splitting issue.
.PARAMETER ProjectRoot
Optional ESP-IDF project to build instead of the firmware, for example
tools\bringup (the bring-up image). Its build directory defaults to its own
"build" folder.
.PARAMETER ComponentCache
Optional component-manager cache directory. The bring-up build passes the
firmware's (build\component-cache) so the components both pin are reused.
#>
[CmdletBinding()]
param(
    [string]$IdfPath = $env:IDF_PATH,
    [string]$ToolsPath = $env:IDF_TOOLS_PATH,
    [string]$PythonEnvPath = $env:IDF_PYTHON_ENV_PATH,
    [string]$BuildDirectory,
    [ValidateRange(1, 64)][int]$Jobs = 8,
    [switch]$ConfigureOnly,
    [string]$ProjectRoot,
    [string]$ComponentCache
)
$ErrorActionPreference = 'Stop'
$projectRoot = if ($ProjectRoot) { (Resolve-Path -LiteralPath $ProjectRoot).Path }
               else { Split-Path -Parent $PSScriptRoot }
$buildDir = if ($BuildDirectory) { [System.IO.Path]::GetFullPath($BuildDirectory) }
            else { Join-Path $projectRoot 'build' }
$initialEnvironment = [System.Environment]::GetEnvironmentVariables('Process')
$initialLocation = Get-Location
$buildExitCode = 1
try {
    foreach ($entry in @(@('IdfPath', $IdfPath), @('ToolsPath', $ToolsPath), @('PythonEnvPath', $PythonEnvPath))) {
        if (-not $entry[1] -or -not (Test-Path -LiteralPath $entry[1] -PathType Container)) {
            throw "Supply -$($entry[0]) pointing to the existing installation, or activate its ESP-IDF environment."
        }
    }
    $IdfPath = (Resolve-Path -LiteralPath $IdfPath).Path
    $ToolsPath = (Resolve-Path -LiteralPath $ToolsPath).Path
    $PythonEnvPath = (Resolve-Path -LiteralPath $PythonEnvPath).Path
    $pythonExe = Join-Path $PythonEnvPath 'Scripts\python.exe'
    $idfPy = Join-Path $IdfPath 'tools\idf.py'
    $idfTools = Join-Path $IdfPath 'tools\idf_tools.py'
    foreach ($file in @($pythonExe, $idfPy, $idfTools)) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "File not found: $file" }
    }
    $version = Get-Content -LiteralPath (Join-Path $IdfPath 'tools\cmake\version.cmake') -Raw
    foreach ($part in @(@('MAJOR', 6), @('MINOR', 1), @('PATCH', 1))) {
        if ($version -notmatch ('set\(IDF_VERSION_' + $part[0] + '\s+' + $part[1] + '\)')) {
            throw 'This migration build requires ESP-IDF 6.1.1.'
        }
    }
    foreach ($folder in @('logs', 'tmp', 'component-cache', 'ccache')) {
        New-Item -ItemType Directory -Path (Join-Path $buildDir $folder) -Force | Out-Null
    }
    $env:IDF_PATH = $IdfPath
    $env:IDF_TOOLS_PATH = $ToolsPath
    $env:IDF_PYTHON_ENV_PATH = $PythonEnvPath
    $env:IDF_TARGET = 'esp32s3'
    $env:PYTHONDONTWRITEBYTECODE = '1'
    $env:IDF_COMPONENT_CACHE_PATH = if ($ComponentCache) { [System.IO.Path]::GetFullPath($ComponentCache) }
                                    else { Join-Path $buildDir 'component-cache' }
    $env:CCACHE_DIR = Join-Path $buildDir 'ccache'
    $env:CMAKE_BUILD_PARALLEL_LEVEL = [string]$Jobs
    $env:TEMP = Join-Path $buildDir 'tmp'
    $env:TMP = $env:TEMP
    $env:IDF_DEACTIVATE_FILE_PATH = Join-Path $env:TEMP 'idf-deactivate.json'
    Set-Location -LiteralPath $projectRoot

    # IDF's tool metadata chooses installed versions. Never evaluate shell text.
    $ErrorActionPreference = 'Continue'
    $exportLines = & $pythonExe $idfTools export --format key-value 2> (Join-Path $buildDir 'logs\environment.stderr.log')
    $exportExitCode = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($exportExitCode -ne 0) { throw "IDF tools export failed; see $buildDir/logs/environment.stderr.log." }
    foreach ($line in $exportLines) {
        $line = [string]$line
        $separator = $line.IndexOf('=')
        if ($separator -lt 1) { continue }
        $name = $line.Substring(0, $separator)
        $value = $line.Substring($separator + 1)
        if ($name -ieq 'PATH') { $value = $value.Replace('%PATH%', $env:PATH) }
        [System.Environment]::SetEnvironmentVariable($name, $value, 'Process')
    }
    # Use this venv even if another Python is on the inherited PATH.
    $env:PATH = (Join-Path $PythonEnvPath 'Scripts') + ';' + $env:PATH
    & $pythonExe --version
    & $pythonExe $idfPy --version
    if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF environment validation failed.' }
    foreach ($tool in @('cmake', 'ninja', 'xtensa-esp32s3-elf-gcc')) {
        $command = Get-Command $tool -CommandType Application -ErrorAction Stop
        Write-Host "$tool = $($command.Source)"
    }
    $idfArgs = @($idfPy, '-B', $buildDir, '-DIDF_TARGET=esp32s3')
    if ($ConfigureOnly) { $idfArgs += 'reconfigure' }
    else { $idfArgs += 'build' }
    $logPath = Join-Path $buildDir ('logs\' + $(if ($ConfigureOnly) { 'configure.log' } else { 'build.log' }))
    Write-Host "Action: $(if ($ConfigureOnly) { 'reconfigure' } else { 'build' }); target: esp32s3"
    Write-Host "Log: $logPath"
    $ErrorActionPreference = 'Continue'
    & $pythonExe @idfArgs 2>&1 | ForEach-Object { $_.ToString() } | Tee-Object -FilePath $logPath
    $buildExitCode = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
} finally {
    Set-Location -LiteralPath $initialLocation.Path
    $currentEnvironment = [System.Environment]::GetEnvironmentVariables('Process')
    foreach ($name in $currentEnvironment.Keys) {
        if (-not $initialEnvironment.Contains($name)) {
            [System.Environment]::SetEnvironmentVariable($name, $null, 'Process')
        }
    }
    foreach ($name in $initialEnvironment.Keys) {
        [System.Environment]::SetEnvironmentVariable($name, $initialEnvironment[$name], 'Process')
    }
}
exit $buildExitCode
