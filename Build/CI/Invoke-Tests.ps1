<#
.SYNOPSIS
    Runs every *Test.exe under a binary folder and fails when one of them fails.
.DESCRIPTION
    Each executable runs one QTest::qExec per test class with the same arguments, so an -o file keeps
    only the last class and the console output does not reach the job log. The output goes to named
    pipes instead, one connection per class: the text log is printed, a JUnit report per class goes to LogDir.
    Parallel executables run at once; the log of each one is printed when it ends.
#>
param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $LogDir,
    [int] $Parallel = [Environment]::ProcessorCount
)

$ErrorActionPreference = 'Stop'
$env:QT_QPA_PLATFORM = 'offscreen'

Remove-Item -Path $LogDir -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$stopMessage = '<stop-collector>'

# Writes what each connection to the pipe sends to its own file, until the stop message arrives.
# The next instance waits before the current one is read: a class of a millisecond opens, writes and closes
# the pipe before a wait started after the read would begin, and that wait then fails.
$collectorScript = {
    param($pipeName, $filePattern, $stopMessage, $ready)
    function New-Instance {
        $server = New-Object System.IO.Pipes.NamedPipeServerStream($pipeName, 'In', -1, 'Byte', 'Asynchronous')
        return [pscustomobject]@{ Server = $server; Connection = $server.WaitForConnectionAsync() }
    }
    $instance = New-Instance
    $ready.Set()
    $index = 0
    while ($true) {
        $current = $instance
        $connected = $true
        try {
            $current.Connection.GetAwaiter().GetResult()
        }
        catch [System.IO.IOException] {
            $connected = $false
        }
        $instance = New-Instance
        $text = ''
        if ($connected) {
            $text = (New-Object System.IO.StreamReader($current.Server)).ReadToEnd()
        }
        else {
            $text = '<the output of this class was lost: the pipe closed before it was accepted>'
        }
        $current.Server.Dispose()
        if ($text -eq $stopMessage) {
            break
        }
        if ($text.Length -eq 0) {
            continue
        }
        $index++
        [System.IO.File]::WriteAllText(($filePattern -f $index), $text)
    }
    $instance.Server.Dispose()
}

function Start-PipeCollector([string] $PipeName, [string] $FilePattern) {
    $ready = New-Object System.Threading.ManualResetEvent($false)
    $shell = [powershell]::Create().AddScript($collectorScript).AddArgument($PipeName).AddArgument($FilePattern).AddArgument($stopMessage).AddArgument($ready)
    $collector = [pscustomobject]@{ Pipe = $PipeName; Shell = $shell; Handle = $shell.BeginInvoke() }

    # The test executable must not open the pipe before it waits for a connection
    if (-not $ready.WaitOne(10000)) {
        throw "Pipe $PipeName was not created: $($shell.Streams.Error)"
    }
    $ready.Dispose()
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

function Start-TestRun($Exe) {
    $name = $Exe.BaseName
    $classDir = Join-Path $LogDir "$name.parts"
    New-Item -ItemType Directory -Force -Path $classDir | Out-Null
    $textPipe = "imtcore-test-$name-txt"
    $xmlPipe = "imtcore-test-$name-xml"
    $run = [pscustomobject]@{
        Name = $name
        ClassDir = $classDir
        Console = Join-Path $classDir 'console.out'
        ConsoleErrors = Join-Path $classDir 'console.err'
        TextCollector = Start-PipeCollector $textPipe (Join-Path $classDir '{0:D3}.txt')
        XmlCollector = Start-PipeCollector $xmlPipe (Join-Path $LogDir "$name.{0:D3}.xml")
        Watch = [Diagnostics.Stopwatch]::StartNew()
        Process = $null
    }
    $arguments = "-o \\.\pipe\$textPipe,txt -o \\.\pipe\$xmlPipe,junitxml -maxwarnings 0"
    # Each executable gets its own temp folder: components clean up shared subfolders of the temp folder
    $tempDir = Join-Path $tempRoot $name
    New-Item -ItemType Directory -Force -Path $tempDir | Out-Null
    $env:TEMP = $tempDir
    $env:TMP = $tempDir
    try {
        $run.Process = Start-Process -FilePath $Exe.FullName -ArgumentList $arguments -NoNewWindow -PassThru `
            -RedirectStandardOutput $run.Console -RedirectStandardError $run.ConsoleErrors
    }
    finally {
        $env:TEMP = $systemTemp
        $env:TMP = $systemTmp
    }
    # The exit code is only kept when the handle is taken before the process ends
    $null = $run.Process.Handle
    return $run
}

function Complete-TestRun($Run) {
    $Run.Process.WaitForExit()
    $code = $Run.Process.ExitCode
    Stop-PipeCollector $Run.TextCollector
    Stop-PipeCollector $Run.XmlCollector

    $name = $Run.Name
    $textLog = Join-Path $LogDir "$name.txt"
    $parts = @(Get-ChildItem -Path $Run.ClassDir -Filter '*.txt' | Sort-Object Name)
    if ($parts) {
        $parts | Get-Content | Set-Content -Path $textLog
    }
    else {
        Set-Content -Path $textLog -Value "$name wrote no test output"
    }
    # Anything written past the test log, such as a crash message
    foreach ($console in $Run.Console, $Run.ConsoleErrors) {
        if ((Get-Item $console).Length -gt 0) {
            Get-Content $console | Add-Content -Path $textLog
        }
    }
    Remove-Item -Path $Run.ClassDir -Recurse -Force

    Write-Host "::group::$name ($([int]$Run.Watch.Elapsed.TotalSeconds) s)"
    Get-Content $textLog | ForEach-Object { Write-Host $_ }
    Write-Host '::endgroup::'

    if ($code -ne 0) {
        Write-Host "::error title=$name::$name exited with code $code"
        Select-String -Path $textLog -Pattern '^FAIL!' -Context 0, 1 | ForEach-Object {
            Write-Host $_.Line
            $_.Context.PostContext | ForEach-Object { Write-Host $_ }
        }
        return $false
    }
    return $true
}

$systemTemp = $env:TEMP
$systemTmp = $env:TMP
$tempRoot = Join-Path $systemTemp 'imtcore-tests'

$failed = @()
$queue = New-Object System.Collections.Queue
Get-ChildItem -Path $BinDir -Recurse -Filter '*Test.exe' | Sort-Object FullName | ForEach-Object { $queue.Enqueue($_) }
$running = @()
while ($queue.Count -gt 0 -or $running.Count -gt 0) {
    while ($queue.Count -gt 0 -and $running.Count -lt $Parallel) {
        $running += Start-TestRun $queue.Dequeue()
    }
    $finished = @($running | Where-Object { $_.Process.HasExited })
    if ($finished.Count -eq 0) {
        Start-Sleep -Milliseconds 200
        continue
    }
    foreach ($run in $finished) {
        if (-not (Complete-TestRun $run)) {
            $failed += $run.Name
        }
    }
    $running = @($running | Where-Object { $finished -notcontains $_ })
}

if ($failed) {
    Write-Host "Failed: $($failed -join ', ')"
    exit 1
}
