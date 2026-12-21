# Runs locally on a logged-in Windows desktop. No audio or camera endpoint is opened.
param(
    [switch]$Endurance,
    [switch]$Offline,
    [string]$BuildFolder
)
$ErrorActionPreference = 'Stop'
$source = Split-Path -Parent $PSScriptRoot
if (!$BuildFolder) { $BuildFolder = Join-Path $source 'build\qa' }
$BuildFolder = [IO.Path]::GetFullPath($BuildFolder)
& (Join-Path $source 'build.cmd') $BuildFolder test
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }
$binary = Join-Path $BuildFolder 'QingFrameTests.exe'
$tasks = @('basic','storage','workflow','studio','layout','pointer','display','board','standalone','rates','motion','codecs','record-codecs','ui')
if ($Endurance) { $tasks += 'endurance' }
if ($Offline) { $tasks += 'offline' }
foreach ($task in $tasks) {
    $settings = @{
        FilePath=$binary
        WorkingDirectory=$BuildFolder
        Wait=$true
        PassThru=$true
        WindowStyle='Hidden'
    }
    if ($task -ne 'basic') { $settings.ArgumentList=$task }
    Write-Host "Running $task"
    $process = Start-Process @settings
    $path = Join-Path $BuildFolder 'test-clips\result.txt'
    Get-Content -LiteralPath $path -Encoding utf8
    Copy-Item -LiteralPath $path -Destination (Join-Path $BuildFolder "$task.log") -Force
    if ($process.ExitCode -ne 0) { throw "Test $task exited with $($process.ExitCode)" }
}
Write-Host "Passed $($tasks.Count) checks. Files in $BuildFolder"
