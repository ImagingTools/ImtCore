<#
.SYNOPSIS
    Runs every *Test.exe under a binary folder and fails when one of them fails.
.DESCRIPTION
    Same rules as the TeamCity "Run Tests" step: a failed executable is run once more with -v2
    and the tail of its log is printed. A JUnit report per executable goes to LogDir.
#>
param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $LogDir
)

$env:QT_QPA_PLATFORM = 'offscreen'

Remove-Item -Path $LogDir -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$failed = @()
Get-ChildItem -Path $BinDir -Recurse -Filter '*Test.exe' | Sort-Object FullName | ForEach-Object {
    $name = $_.BaseName
    Write-Host "::group::$name"
    # Without the pipe the text output of a QtTest executable does not reach the log.
    & $_.FullName -o "$(Join-Path $LogDir "$name.xml"),junitxml" -o '-,txt' -maxwarnings 0 | Out-Host
    $code = $LASTEXITCODE
    Write-Host '::endgroup::'
    if ($code -ne 0) {
        $failed += $name
        Write-Host "::error title=$name::$name exited with code $code"
        $log = Join-Path $LogDir "$name.txt"
        & $_.FullName -v2 -maxwarnings 0 -o "$log,txt" | Out-Null
        Get-Content $log -Tail 80 | ForEach-Object { Write-Host $_ }
    }
}

if ($failed) {
    Write-Host "Failed: $($failed -join ', ')"
    exit 1
}
