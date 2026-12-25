<#
.SYNOPSIS
    Stamps the version of one repository and builds it with CMake and Ninja (Release).
.DESCRIPTION
    Runs the same commands as the TeamCity build steps. The MSVC environment must be loaded.
    When sccache is on PATH, it is used as the compiler launcher. Targets limits the build to the given targets.
    The output is kept in build.log of the build folder, where describe_failure.py finds the errors.
#>
param(
    [Parameter(Mandatory)] [string] $RepoDir,
    [string] $VersionScript = 'Build\Git\UpdateVersion.bat',
    [string[]] $CMakeArgs = @(),
    [string[]] $Targets = @()
)

$ErrorActionPreference = 'Stop'

$versionPath = Join-Path $RepoDir $VersionScript
if (Test-Path $versionPath) {
    Push-Location (Split-Path $versionPath)
    & cmd.exe /c "`"$versionPath`""
    $code = $LASTEXITCODE
    Pop-Location
    if ($code -ne 0) { throw "$VersionScript failed with exit code $code" }
}

$buildDir = Join-Path $RepoDir 'Build\CMake\build-release'
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
$buildLog = Join-Path $buildDir 'build.log'

$launcher = @()
if (Get-Command sccache -ErrorAction SilentlyContinue) {
    $launcher = @('-DCMAKE_C_COMPILER_LAUNCHER=sccache', '-DCMAKE_CXX_COMPILER_LAUNCHER=sccache')
}

$configureArgs = @('-S', (Join-Path $RepoDir 'Build\CMake'), '-B', $buildDir, '-GNinja', '-DCMAKE_BUILD_TYPE=Release') + $launcher + $CMakeArgs
& cmake.exe @configureArgs 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $buildLog
if ($LASTEXITCODE -ne 0) { throw "CMake configure of $RepoDir failed" }

$buildArgs = @('--build', $buildDir)
if ($Targets) { $buildArgs += @('--target') + $Targets }
& cmake.exe @buildArgs 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $buildLog -Append
if ($LASTEXITCODE -ne 0) { throw "Build of $RepoDir failed" }
