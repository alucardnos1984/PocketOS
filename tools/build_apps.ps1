<#
.SYNOPSIS
Builds PocketOS dynamic modules (apps, watchfaces, loader tests) on Windows and
checks that each one can be loaded by the firmware built in -FirmwareBuild.
.DESCRIPTION
The Windows counterpart of tools/build_apps.sh, with the same steps and the
same checks (both scripts call tools/module_sync.py and tools/check_module.py):

  1. Derives the options a module must share with the firmware (LVGL layout
     and C library) from the firmware's sdkconfig.
  2. Per module: deletes build/so_objs (project_so() does not track headers),
     reconfigures a build/ made with another compiler, regenerates an
     sdkconfig that disagrees with the firmware, runs 'idf.py so'.
  3. Checks the .so: entry points, ABI constant, every undefined symbol in the
     firmware table, relocation types the loader handles, the firmware's C
     library, no local paths. Records warnings, size and dependency problems.

A failing module does not stop the others. Results go to -ReportDirectory as
modules.json, modules.csv and modules.md. Nothing is installed, copied to a
card or sent to a board.

Build the firmware first (tools/build_firmware.ps1): the firmware's sdkconfig,
its generated config and components/aos_dynapp/aos_symbols.c are the
reference. Use a repository path without spaces (see BUILDING.md).
.EXAMPLE
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\build_apps.ps1 `
  -IdfPath C:\esp\v6.1.1\esp-idf -ToolsPath C:\Espressif `
  -PythonEnvPath C:\Espressif\tools\python\v6.1.1\venv
.EXAMPLE
.\tools\build_apps.ps1 -Modules gemas,face_agua      # just these
.\tools\build_apps.ps1 -IncludeTests                 # also tools/so_tests/*
#>
[CmdletBinding()]
param(
    [string]$IdfPath = $env:IDF_PATH,
    [string]$ToolsPath = $env:IDF_TOOLS_PATH,
    [string]$PythonEnvPath = $env:IDF_PYTHON_ENV_PATH,
    [string[]]$Modules,
    [switch]$IncludeTests,
    [string]$FirmwareBuild,
    [string]$ReportDirectory,
    [ValidateRange(1, 64)][int]$Jobs = 8
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if ($projectRoot -match '\s') { throw "The repository path '$projectRoot' contains a space; see docs/BUILDING.md." }
$fwBuild = if ($FirmwareBuild) { [System.IO.Path]::GetFullPath($FirmwareBuild) } else { Join-Path $projectRoot 'build' }
$reportDir = if ($ReportDirectory) { [System.IO.Path]::GetFullPath($ReportDirectory) } else { Join-Path $fwBuild 'module-report' }
$initialEnvironment = [System.Environment]::GetEnvironmentVariables('Process')
$initialLocation = Get-Location
$exitCode = 1
$copiedTests = @()

# Windows PowerShell 5.1 writes UTF-8 with a byte-order mark, which JSON
# readers refuse: the reports are written without one.
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
function Write-Report([string]$path, $lines) {
    [System.IO.File]::WriteAllText($path, ((@($lines) -join "`n") + "`n"), $utf8NoBom)
}

function Get-FailureKind([string]$log) {
    if (-not (Test-Path -LiteralPath $log)) { return 'no-log' }
    $text = Get-Content -LiteralPath $log -Raw
    if ($text -match 'version solving failed|Because .* depends on|Cannot find a satisfying|ComponentManager|idf_component_manager.*(error|ERROR)') { return 'dependency' }
    if ($text -match ': error: |: fatal error: ') { return 'compile' }
    if ($text -match 'undefined reference|ld(\.exe)?: ') { return 'link' }
    if ($text -match 'CMake Error') { return 'cmake' }
    return 'other'
}

function Get-FirstErrors([string]$log, [int]$count = 6) {
    if (-not (Test-Path -LiteralPath $log)) { return @() }
    $esc = [string][char]27
    $lines = Get-Content -LiteralPath $log | ForEach-Object { $_.Replace($esc, '') -replace '\[[0-9;]*m', '' } |
        Where-Object { $_ -match ': error: |: fatal error: |CMake Error|ERROR:|version solving failed|undefined reference|FAILED:' }
    return @($lines | Select-Object -First $count | ForEach-Object { $_.Replace($projectRoot, '<repo>') })
}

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
            throw 'The module build requires ESP-IDF 6.1.1, the firmware''s SDK.'
        }
    }

    # The firmware is the reference: its configuration, its generated config
    # and its export table.
    $fwSdkconfig = Join-Path $projectRoot 'sdkconfig'
    $table = Join-Path $projectRoot 'components\aos_dynapp\aos_symbols.c'
    foreach ($file in @($fwSdkconfig, (Join-Path $fwBuild 'config\sdkconfig.h'), $table)) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "$file is missing: build the firmware first (tools/build_firmware.ps1)." }
    }
    if (-not (Select-String -LiteralPath $table -Pattern 'ESP_ELFSYM_EXPORT' -Quiet)) {
        throw 'The symbol table is empty: build the firmware, run tools/gen_symbols.py, build it again.'
    }

    New-Item -ItemType Directory -Path $reportDir -Force | Out-Null
    $env:IDF_PATH = $IdfPath
    $env:IDF_TOOLS_PATH = $ToolsPath
    $env:IDF_PYTHON_ENV_PATH = $PythonEnvPath
    $env:IDF_TARGET = 'esp32s3'
    $env:PYTHONDONTWRITEBYTECODE = '1'
    $env:CMAKE_BUILD_PARALLEL_LEVEL = [string]$Jobs
    # One compiler cache for every module: they compile the same ESP-IDF and
    # LVGL sources. BASEDIR makes the repository paths relative so the
    # modules can share entries. The .so objects themselves are compiled by
    # project_so() without the cache.
    $env:CCACHE_DIR = Join-Path $fwBuild 'module-ccache'
    $env:CCACHE_BASEDIR = $projectRoot
    $env:CCACHE_NOHASHDIR = 'true'
    $env:IDF_COMPONENT_CACHE_PATH = Join-Path $fwBuild 'module-component-cache'
    $ErrorActionPreference = 'Continue'
    $exportAll = & $pythonExe $idfTools export --format key-value 2>&1
    $exportExitCode = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    $exportLines = @($exportAll | Where-Object { $_ -isnot [System.Management.Automation.ErrorRecord] })
    Write-Report (Join-Path $reportDir 'environment.stderr.log') @($exportAll |
        Where-Object { $_ -is [System.Management.Automation.ErrorRecord] } | ForEach-Object { $_.ToString() })
    if ($exportExitCode -ne 0) { throw "IDF tools export failed; see $reportDir\environment.stderr.log." }
    foreach ($line in $exportLines) {
        $line = [string]$line
        $separator = $line.IndexOf('=')
        if ($separator -lt 1) { continue }
        $name = $line.Substring(0, $separator)
        $value = $line.Substring($separator + 1)
        if ($name -ieq 'PATH') { $value = $value.Replace('%PATH%', $env:PATH) }
        [System.Environment]::SetEnvironmentVariable($name, $value, 'Process')
    }
    $env:PATH = (Join-Path $PythonEnvPath 'Scripts') + ';' + $env:PATH
    $gcc = (Get-Command 'xtensa-esp32s3-elf-gcc' -CommandType Application -ErrorAction Stop).Source
    $toolchainDir = (Split-Path -Parent $gcc).Replace('\', '/')

    # 1. What every module must share with the firmware.
    $sync = Join-Path $projectRoot 'build\aos_module_sync.defaults'
    & $pythonExe (Join-Path $PSScriptRoot 'module_sync.py') write --sdkconfig $fwSdkconfig --output $sync
    if ($LASTEXITCODE -ne 0) { throw 'tools/module_sync.py write failed.' }

    # Which modules.
    $list = @()
    if ($Modules) {
        foreach ($m in $Modules) { foreach ($n in ($m -split ',')) { if ($n.Trim()) { $list += $n.Trim() } } }
    } else {
        $list += Get-ChildItem -LiteralPath (Join-Path $projectRoot 'apps') -Directory | Sort-Object Name | ForEach-Object Name
        $list += Get-ChildItem -LiteralPath (Join-Path $projectRoot 'faces') -Directory | Sort-Object Name | ForEach-Object Name
        # Only directories that are modules: faces/common is the faces' shared
        # header, not a project, and counting it made the run say "/116".
        $list = @($list | Where-Object {
            (Test-Path -LiteralPath (Join-Path $projectRoot ('apps\' + $_ + '\main')) -PathType Container) -or
            (Test-Path -LiteralPath (Join-Path $projectRoot ('faces\' + $_ + '\main')) -PathType Container) })
    }
    # Loader tests live in tools/so_tests and are built from a temporary copy in
    # apps/, as tools/so_tests/README.md does by hand. The copy is removed.
    if ($IncludeTests) {
        foreach ($t in (Get-ChildItem -LiteralPath (Join-Path $projectRoot 'tools\so_tests') -Directory)) {
            $dest = Join-Path $projectRoot ('apps\' + $t.Name)
            if (Test-Path -LiteralPath $dest) { throw "apps\$($t.Name) already exists; not overwriting it with the test copy." }
            Copy-Item -LiteralPath $t.FullName -Destination $dest -Recurse
            $copiedTests += $dest
            $list += $t.Name
        }
    }

    $results = @()
    $index = 0
    foreach ($module in $list) {
        $index++
        $dir = Join-Path $projectRoot ('apps\' + $module)
        $kind = 'app'
        if ($copiedTests -contains $dir) { $kind = 'test' }
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'main') -PathType Container) -and
            (Test-Path -LiteralPath (Join-Path $projectRoot ('faces\' + $module + '\main')) -PathType Container)) {
            $dir = Join-Path $projectRoot ('faces\' + $module)
            $kind = 'face'
        }
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'main') -PathType Container)) { continue }
        Write-Host ("=== [{0}/{1}] {2} ({3}) ===" -f $index, $list.Count, $module, $kind)
        $started = Get-Date
        $build = Join-Path $dir 'build'
        $row = [ordered]@{ module = $module; kind = $kind; build = 'failed'; failure = ''; size = $null; abi = $null;
                           abi_expected = $null; symbols_required = $null; symbols_missing = ''; relocations = '';
                           checks = ''; warnings_module = $null; warnings_repo = $null; local_paths = ''; s32c1i = $null;
                           compat = ''; seconds = $null; errors = @() }

        Remove-Item -LiteralPath (Join-Path $build 'so_objs') -Recurse -Force -ErrorAction SilentlyContinue
        # A new ESP-IDF brings a new compiler, and CMake keeps the old one's
        # path in its cache: configure again, keeping the sources.
        $cache = Join-Path $build 'CMakeCache.txt'
        if ((Test-Path -LiteralPath $cache) -and -not (Select-String -LiteralPath $cache -SimpleMatch $toolchainDir -Quiet)) {
            Write-Host '  (another compiler than the one this build/ knew: configuring again)'
            foreach ($stale in @('CMakeCache.txt', 'CMakeFiles', 'bootloader', 'bootloader-prefix')) {
                Remove-Item -LiteralPath (Join-Path $build $stale) -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
        # Values already in an sdkconfig win over SDKCONFIG_DEFAULTS: when the
        # app's disagrees with the firmware it is regenerated (a full rebuild).
        $appSdkconfig = Join-Path $dir 'sdkconfig'
        if (Test-Path -LiteralPath $appSdkconfig) {
            & $pythonExe (Join-Path $PSScriptRoot 'module_sync.py') stale --sync $sync --app-sdkconfig $appSdkconfig
            if ($LASTEXITCODE -ne 0) { Remove-Item -LiteralPath $appSdkconfig -Force }
        }
        New-Item -ItemType Directory -Path $build -Force | Out-Null
        $log = Join-Path $build 'idf_so.log'
        $defaults = (Join-Path $dir 'sdkconfig.defaults').Replace('\', '/') + ';' + $sync.Replace('\', '/')

        $ErrorActionPreference = 'Continue'
        & $pythonExe $idfPy -C $dir "-DSDKCONFIG_DEFAULTS=$defaults" so 2>&1 |
            ForEach-Object { if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.Exception.Message } else { $_.ToString() } } |
            ForEach-Object { if ($_ -eq 'System.Management.Automation.RemoteException') { '' } else { $_ } } |
            Out-File -LiteralPath $log -Encoding utf8
        $idfExit = $LASTEXITCODE
        $ErrorActionPreference = 'Stop'
        $linked = Select-String -LiteralPath $log -Pattern 'Linking .*\.so completed' -Quiet
        $so = Get-ChildItem -LiteralPath $build -Filter '*.so' -File -ErrorAction SilentlyContinue | Select-Object -First 1

        if ($idfExit -ne 0 -or -not $linked -or -not $so) {
            $row.failure = Get-FailureKind $log
            $row.errors = Get-FirstErrors $log
            Write-Host "  BUILD FAILED ($($row.failure)). Last lines of $log`:"
            Get-Content -LiteralPath $log -Tail 12 | ForEach-Object { Write-Host "    $_" }
        } else {
            $row.build = 'ok'
            $json = Join-Path $build 'module_check.json'
            $checkKind = if ($kind -eq 'face') { 'face' } else { 'app' }
            & $pythonExe (Join-Path $PSScriptRoot 'check_module.py') --so $so.FullName --kind $checkKind `
                --firmware-build $fwBuild --log $log --json $json
            $checkExit = $LASTEXITCODE
            if (Test-Path -LiteralPath $json) {
                $r = Get-Content -LiteralPath $json -Raw | ConvertFrom-Json
                $row.size = $r.size; $row.abi = $r.abi; $row.abi_expected = $r.abi_expected
                $row.symbols_required = $r.symbols_required
                $row.s32c1i = $r.hw_atomics_s32c1i
                $row.compat = $r.compat.module
                $row.symbols_missing = ($r.symbols_missing -join ' ')
                $row.relocations = (($r.relocations.PSObject.Properties | Sort-Object Name |
                    ForEach-Object { '{0}={1}' -f ($_.Name -replace '^R_XTENSA_', ''), $_.Value }) -join ' ')
                $row.checks = (($r.checks.PSObject.Properties | ForEach-Object {
                    '{0}:{1}' -f $_.Name, $(if ($_.Value.ok) { 'ok' } else { 'FAIL' }) }) -join ' ')
                if ($r.warnings) {
                    $row.warnings_module = @($r.warnings.module).Count
                    $row.warnings_repo = @($r.warnings.repo).Count
                }
                if (-not $r.checks.paths.ok) { $row.local_paths = $r.checks.paths.detail }
                $row.errors = @($r.problems)
                Copy-Item -LiteralPath $json -Destination (Join-Path $reportDir ($module + '.check.json')) -Force
            }
            if ($checkExit -ne 0) { $row.build = 'built-check-failed' }
        }
        $row.seconds = [int]((Get-Date) - $started).TotalSeconds
        if ($kind -eq 'test' -and $so) {
            Copy-Item -LiteralPath $so.FullName -Destination (Join-Path $reportDir $so.Name) -Force
        }
        Copy-Item -LiteralPath $log -Destination (Join-Path $reportDir ($module + '.idf_so.log')) -Force -ErrorAction SilentlyContinue
        $results += [pscustomobject]$row
        # Written after every module, so an interrupted run still leaves a matrix.
        Write-Report (Join-Path $reportDir 'modules.json') (ConvertTo-Json -InputObject @($results) -Depth 4)
    }

    Write-Report (Join-Path $reportDir 'modules.csv') ($results | Select-Object module, kind, build, failure, size, abi,
        abi_expected, symbols_required, symbols_missing, relocations, checks, warnings_module, warnings_repo,
        s32c1i, compat, local_paths, seconds | ConvertTo-Csv -NoTypeInformation)
    $md = @('| Module | Kind | Result | Size (B) | ABI | Symbols | Missing | Relocations | Warnings (module/repo) | s32c1i | Notes |',
            '| --- | --- | --- | ---: | --- | ---: | --- | --- | --- | ---: | --- |')
    foreach ($r in $results) {
        $notes = if ($r.build -eq 'ok') { '' } else { (@($r.failure) + @($r.errors | Select-Object -First 2)) -join '; ' }
        $md += ('| {0} | {1} | {2} | {3} | {4} | {5} | {6} | {7} | {8}/{9} | {10} | {11} |' -f $r.module, $r.kind, $r.build,
            $r.size, $(if ($null -ne $r.abi) { "$($r.abi) (fw $($r.abi_expected))" } else { '' }), $r.symbols_required,
            $r.symbols_missing, $r.relocations, $r.warnings_module, $r.warnings_repo, $r.s32c1i, ($notes -replace '\|', '/'))
    }
    Write-Report (Join-Path $reportDir 'modules.md') $md

    $ok = @($results | Where-Object { $_.build -eq 'ok' }).Count
    Write-Host ''
    Write-Host ("{0} modules: {1} ok, {2} not. Matrix: {3}" -f $results.Count, $ok, ($results.Count - $ok), $reportDir)
    if ($ok -eq $results.Count) {
        Write-Host 'Built. NOT INSTALLED: the .so files are in apps/*/build and faces/*/build.'
        $exitCode = 0
    }
} finally {
    foreach ($copy in $copiedTests) {
        if (Test-Path -LiteralPath $copy) { Remove-Item -LiteralPath $copy -Recurse -Force }
    }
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
exit $exitCode
