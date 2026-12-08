param([string]$BuildDirectory = 'build/release-v04-final', [switch]$HeadlessTests = $true, [string]$VisualStudioDirectory = '', [string]$TestFilter = '', [switch]$ReuseConfiguration, [switch]$CleanBuild)
$ErrorActionPreference = 'Stop'
if ($BuildDirectory -notmatch '^[A-Za-z0-9_/-]+$' -or $BuildDirectory.Contains('..')) { throw 'Use a relative build folder inside the project.' }
$env:VSLANG = '1033'
$projectDir = $PSScriptRoot
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsDir = $VisualStudioDirectory
if (!$vsDir) { $vsDir = & $vswherePath -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
if (!$vsDir) { throw 'Install Visual Studio Build Tools with Desktop development with C++.' }
$devShell = Join-Path $vsDir 'Common7/Tools/Launch-VsDevShell.ps1'
$taskOriginalPath = $env:PATH
if ($VisualStudioDirectory) {
    Import-Module (Join-Path $vsDir 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vsDir -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
} else {
    & $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
$env:PATH = $env:PATH + ';' + $taskOriginalPath
$env:VSLANG = '1033'
$ninjaPath = Join-Path $vsDir 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe'
# MSVC/CMake subprocesses can fail on Korean paths. A temporary drive alias
# gives all build tools an ASCII path without copying or moving project files.
$driveLetter = @('Z','Y','X','W','V') | Where-Object { !(Test-Path "${_}:/") } | Select-Object -First 1
if (!$driveLetter) { throw 'No free drive letter for the temporary build alias.' }
subst "${driveLetter}:" $projectDir
if ($LASTEXITCODE) { throw 'Cannot create temporary build alias' }
try {
    $buildRoot = "${driveLetter}:/"
    $outputDir = "${buildRoot}$BuildDirectory"
    if ($ReuseConfiguration) {
        if (!(Test-Path -LiteralPath "$outputDir/CMakeCache.txt" -PathType Leaf)) { throw 'ReuseConfiguration requires an existing configured build directory.' }
        cmake -S $buildRoot -B $outputDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninjaPath" -DCMAKE_BUILD_TYPE=Release
    } else {
        cmake --fresh -S $buildRoot -B $outputDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninjaPath" -DCMAKE_BUILD_TYPE=Release
    }
    if ($LASTEXITCODE) { throw 'CMake configure failed' }
    if ($CleanBuild) { cmake --build $outputDir --clean-first }
    else { cmake --build $outputDir }
    if ($LASTEXITCODE) { throw 'Build failed' }
    if ($TestFilter) {
        & (Join-Path $projectDir 'scripts/test-isolated.ps1') -BuildDirectory $outputDir -Filter $TestFilter
    } elseif ($HeadlessTests) {
        # Core regressions and the UX audit fixture, always on the isolated desktop.
        & (Join-Path $projectDir 'scripts/test-isolated.ps1') -BuildDirectory $outputDir -Filter '^(ux_auditor_unit|ui_evidence_comparison_unit|ux_runtime_audit|workflow_access_audit|ligand_spatial|ligand_template_export|quality_regression|pointer_quality|core_tests|layout_refinement|atomic_file_save|mechanism_regression|mechanism_editing|mechanism_graph_editing|cdx_import|plot_layout|november_complex_graphs|reaction_profile_annotations|office_storage_roundtrip|png_export|graph_manager|atom_radicals|label_bond_alignment|document_shortcuts)$'
    } else {
        & (Join-Path $projectDir 'scripts/test-isolated.ps1') -BuildDirectory $outputDir
    }
} finally {
    subst "${driveLetter}:" /D
}
$taskBuiltExe = Join-Path $projectDir "$BuildDirectory/YoungDraw.exe"
$taskRootExe = Join-Path $projectDir 'YoungDraw.exe'
try {
    Copy-Item -LiteralPath $taskBuiltExe -Destination $taskRootExe -Force -ErrorAction Stop
} catch {
    # Windows permits a running executable to be renamed. Preserve its process
    # and open document while publishing the replacement at the usual path.
    $taskPreviousExe = [IO.Path]::GetFullPath((Join-Path $projectDir 'build/locked-executables/YoungDraw.exe'))
    $taskBackupRoot = [IO.Path]::GetFullPath((Join-Path $projectDir 'build')) + [IO.Path]::DirectorySeparatorChar
    if (!$taskPreviousExe.StartsWith($taskBackupRoot, [StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath $taskRootExe -PathType Leaf) -or !(Test-Path -LiteralPath (Split-Path $taskPreviousExe) -PathType Container) -or (Test-Path -LiteralPath $taskPreviousExe)) { throw }
    Move-Item -LiteralPath $taskRootExe -Destination $taskPreviousExe -ErrorAction Stop
    Copy-Item -LiteralPath $taskBuiltExe -Destination $taskRootExe -ErrorAction Stop
}
Write-Host "Run: $projectDir\YoungDraw.exe"
