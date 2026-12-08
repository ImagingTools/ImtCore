<#
.SYNOPSIS
    Runs every *Test.exe under a binary folder and fails when one of them fails.
.DESCRIPTION
    Each executable runs one QTest::qExec per test class with the same arguments, so an -o file keeps
    only the last class and the console output does not reach the job log. The output goes to named
    pipes instead, one connection per class: the text log is printed, a JUnit report per class goes to LogDir.
#>
param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $LogDir
)

$ErrorActionPreference = 'Stop'
$env:QT_QPA_PLATFORM = 'offscreen'

Remove-Item -Path $LogDir -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$stopMessage = '<stop-collector>'

# Writes what each connection to the pipe sends to its own file, until the stop message arrives
$collectorScript = {
    param($pipeName, $filePattern, $stopMessage)
    $unlimited = [System.IO.Pipes.NamedPipeServerStream]::MaxAllowedServerInstances
    $server = New-Object System.IO.Pipes.NamedPipeServerStream($pipeName, 'In', $unlimited)
    $index = 0
    while ($true) {
        $server.WaitForConnection()
        # The next class may open the pipe while this one is read
        $next = New-Object System.IO.Pipes.NamedPipeServerStream($pipeName, 'In', $unlimited)
        $text = (New-Object System.IO.StreamReader($server)).ReadToEnd()
        $server.Dispose()
        $server = $next
        if ($text -eq $stopMessage) {
            break
        }
        # Test-Path probes the pipe with an empty connection
        if ($text.Length -eq 0) {
            continue
        }
        $index++
        [System.IO.File]::WriteAllText(($filePattern -f $index), $text)
    }
    $server.Dispose()
}

function Start-PipeCollector([string] $PipeName, [string] $FilePattern) {
    $shell = [powershell]::Create().AddScript($collectorScript).AddArgument($PipeName).AddArgument($FilePattern).AddArgument($stopMessage)
    $collector = [pscustomobject]@{ Pipe = $PipeName; Shell = $shell; Handle = $shell.BeginInvoke() }

    # The test executable must not open the pipe before it exists
    $deadline = (Get-Date).AddSeconds(10)
    while (-not (Test-Path "\\.\pipe\$PipeName")) {
        if ((Get-Date) -gt $deadline) {
            throw "Pipe $PipeName was not created: $($shell.Streams.Error)"
        }
        Start-Sleep -Milliseconds 50
    }
    return $collector
}

function Stop-PipeCollector($Collector) {
    $client = New-Object System.IO.Pipes.NamedPipeClientStream('.', $Collector.Pipe, 'Out')
    $client.Connect(10000)
    $writer = New-Object System.IO.StreamWriter($client)
    $writer.Write($stopMessage)
    $writer.Dispose()
    $Collector.Shell.EndInvoke($Collector.Handle) | Out-Null
    if ($Collector.Shell.Streams.Error.Count -gt 0) {
        throw "Collector of $($Collector.Pipe) failed: $($Collector.Shell.Streams.Error)"
    }
    $Collector.Shell.Dispose()
}

$failed = @()
Get-ChildItem -Path $BinDir -Recurse -Filter '*Test.exe' | Sort-Object FullName | ForEach-Object {
    $name = $_.BaseName
    $classDir = Join-Path $LogDir "$name.parts"
    New-Item -ItemType Directory -Force -Path $classDir | Out-Null
    $textPipe = "imtcore-test-$name-txt"
    $xmlPipe = "imtcore-test-$name-xml"
    $textCollector = Start-PipeCollector $textPipe (Join-Path $classDir '{0:D3}.txt')
    $xmlCollector = Start-PipeCollector $xmlPipe (Join-Path $LogDir "$name.{0:D3}.xml")

    & $_.FullName -o "\\.\pipe\$textPipe,txt" -o "\\.\pipe\$xmlPipe,junitxml" -maxwarnings 0
    $code = $LASTEXITCODE

    Stop-PipeCollector $textCollector
    Stop-PipeCollector $xmlCollector

    $textLog = Join-Path $LogDir "$name.txt"
    $parts = @(Get-ChildItem -Path $classDir -Filter '*.txt' | Sort-Object Name)
    if ($parts) {
        $parts | Get-Content | Set-Content -Path $textLog
    }
    else {
        Set-Content -Path $textLog -Value "$name wrote no test output"
    }
    Remove-Item -Path $classDir -Recurse -Force

    Write-Host "::group::$name"
    Get-Content $textLog | ForEach-Object { Write-Host $_ }
    Write-Host '::endgroup::'

    if ($code -ne 0) {
        $failed += $name
        Write-Host "::error title=$name::$name exited with code $code"
        Select-String -Path $textLog -Pattern '^FAIL!' -Context 0, 1 | ForEach-Object {
            Write-Host $_.Line
            $_.Context.PostContext | ForEach-Object { Write-Host $_ }
        }
    }
}

if ($failed) {
    Write-Host "Failed: $($failed -join ', ')"
    exit 1
}
