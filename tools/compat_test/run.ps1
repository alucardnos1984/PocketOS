<#
.SYNOPSIS
Runs the firmware's module compatibility reader on accepted and refused modules
in QEMU (ESP32-S3), with no board.
.DESCRIPTION
Builds tools/compat_test against the firmware build's identifier
(build/aos_compat), with test cases made from real modules by make_blobs.py,
and runs it in Espressif's QEMU. It exits 0 only when every case gives the
expected answer. It never touches a board or a serial port.

  .\tools\compat_test\run.ps1 -IdfPath C:\esp\v6.1.1\esp-idf -ToolsPath C:\Espressif `
      -PythonEnvPath C:\Espressif\tools\python\v6.1.1\venv `
      -Ok apps\chatarra\build\chatarra.so,faces\face_agua\build\face_agua.so `
      -Legacy <a .so built before Phase 3.5> [-Other <a .so built for another firmware build>]
#>
[CmdletBinding()]
param(
    [string]$IdfPath = $env:IDF_PATH,
    [string]$ToolsPath = $env:IDF_TOOLS_PATH,
    [string]$PythonEnvPath = $env:IDF_PYTHON_ENV_PATH,
    [Parameter(Mandatory)][string[]]$Ok,
    [Parameter(Mandatory)][string]$Legacy,
    [string[]]$Other = @(),
    [string]$FirmwareBuild,
    [int]$TimeoutSeconds = 60
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$projectRoot = Split-Path -Parent (Split-Path -Parent $here)
if (-not $FirmwareBuild) { $FirmwareBuild = Join-Path $projectRoot 'build' }
$FirmwareBuild = (Resolve-Path -LiteralPath $FirmwareBuild).Path
$build = Join-Path $here 'build'
$initialEnvironment = [System.Environment]::GetEnvironmentVariables('Process')
try {
    foreach ($entry in @(@('IdfPath', $IdfPath), @('ToolsPath', $ToolsPath), @('PythonEnvPath', $PythonEnvPath))) {
        if (-not $entry[1] -or -not (Test-Path -LiteralPath $entry[1] -PathType Container)) {
            throw "Supply -$($entry[0]) pointing to the existing installation."
        }
    }
    $pythonExe = Join-Path $PythonEnvPath 'Scripts\python.exe'
    $env:IDF_PATH = (Resolve-Path -LiteralPath $IdfPath).Path
    $env:IDF_TOOLS_PATH = (Resolve-Path -LiteralPath $ToolsPath).Path
    $env:IDF_PYTHON_ENV_PATH = (Resolve-Path -LiteralPath $PythonEnvPath).Path
    $env:IDF_TARGET = 'esp32s3'
    $ErrorActionPreference = 'Continue'
    $export = & $pythonExe (Join-Path $env:IDF_PATH 'tools\idf_tools.py') export --format key-value 2>$null
    $ErrorActionPreference = 'Stop'
    foreach ($line in $export) {
        $i = ([string]$line).IndexOf('=')
        if ($i -lt 1) { continue }
        $name = $line.Substring(0, $i); $value = $line.Substring($i + 1)
        if ($name -ieq 'PATH') { $value = $value.Replace('%PATH%', $env:PATH) }
        [System.Environment]::SetEnvironmentVariable($name, $value, 'Process')
    }
    $env:PATH = (Join-Path $PythonEnvPath 'Scripts') + ';' + $env:PATH

    New-Item -ItemType Directory -Force -Path (Join-Path $build 'blobs') | Out-Null
    $okArgs = @(); foreach ($o in $Ok) { foreach ($p in ($o -split ',')) { $okArgs += @('--ok', (Resolve-Path -LiteralPath $p).Path) } }
    foreach ($o in $Other) { foreach ($p in ($o -split ',')) { $okArgs += @('--other', (Resolve-Path -LiteralPath $p).Path) } }
    & $pythonExe (Join-Path $here 'make_blobs.py') --firmware-build $FirmwareBuild @okArgs `
        --legacy (Resolve-Path -LiteralPath $Legacy).Path --out (Join-Path $build 'blobs\blobs.c')
    if ($LASTEXITCODE -ne 0) { throw 'make_blobs.py failed.' }

    $idfPy = Join-Path $env:IDF_PATH 'tools\idf.py'
    & $pythonExe $idfPy -C $here -B $build "-DAOS_FIRMWARE_BUILD=$($FirmwareBuild.Replace('\', '/'))" build
    if ($LASTEXITCODE -ne 0) { throw 'Building the test failed.' }
    $flash = Join-Path $build 'flash_4mb.bin'
    Push-Location $build
    try {
        & $pythonExe -m esptool --chip esp32s3 merge-bin --pad-to-size 4MB -o $flash '@flash_args'
        if ($LASTEXITCODE -ne 0) { throw 'esptool merge-bin failed.' }
    } finally { Pop-Location }

    $qemu = (Get-Command 'qemu-system-xtensa' -ErrorAction Stop).Source
    $out = Join-Path $build 'qemu.log'
    $p = Start-Process -FilePath $qemu -PassThru -NoNewWindow -RedirectStandardOutput $out `
        -RedirectStandardError (Join-Path $build 'qemu.err') -ArgumentList @(
            '-nographic', '-no-reboot', '-machine', 'esp32s3',
            '-drive', "file=$flash,if=mtd,format=raw", '-serial', 'mon:stdio')
    if (-not $p.WaitForExit($TimeoutSeconds * 1000)) { $p.Kill(); Write-Warning "QEMU stopped after $TimeoutSeconds s." }
    $lines = Get-Content -LiteralPath $out | Where-Object { $_ -match '^COMPAT' }
    $lines | ForEach-Object { Write-Host $_ }
    $result = [string]($lines | Where-Object { $_ -match '^COMPAT TEST RESULT: ' } | Select-Object -Last 1)
    if ($result -match '^COMPAT TEST RESULT: (\d+)/(\d+)' -and $Matches[1] -eq $Matches[2] -and
        -not ($lines -match '^COMPAT FAIL')) {
        Write-Host 'All cases as expected.'
        exit 0
    }
    Write-Host "Not all cases passed; the full output is in $out."
    exit 1
} finally {
    foreach ($name in @([System.Environment]::GetEnvironmentVariables('Process').Keys)) {
        if (-not $initialEnvironment.Contains($name)) { [System.Environment]::SetEnvironmentVariable($name, $null, 'Process') }
    }
    foreach ($name in $initialEnvironment.Keys) {
        [System.Environment]::SetEnvironmentVariable($name, [string]$initialEnvironment[$name], 'Process')
    }
}
