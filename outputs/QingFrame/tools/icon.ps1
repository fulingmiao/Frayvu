# Use the app's own Direct2D vector mark for every shell and MSI icon.
# No external assets, no changes to the installed application.
param(
    [string]$TestBinary,
    [string]$Output
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
if (!$Output) { $Output = Join-Path $project 'src\app.ico' }
$Output = [IO.Path]::GetFullPath($Output)
if (!$TestBinary) {
    $build = Join-Path $project 'build\icon'
    & (Join-Path $project 'build.cmd') $build test
    if ($LASTEXITCODE) { throw 'Icon renderer build failed' }
    $TestBinary = Join-Path $build 'QingFrameTests.exe'
}
$binary = (Get-Item -LiteralPath $TestBinary).FullName
$path = Join-Path (Split-Path -Parent $binary) 'icon-output'
$working = New-Item -ItemType Directory -Force -Path $path
$process = Start-Process -FilePath $binary -ArgumentList 'icon' -WindowStyle Hidden -WorkingDirectory $working.FullName -Wait -PassThru
if ($process.ExitCode) { throw "Icon renderer failed ($($process.ExitCode))" }
$generated = Join-Path $path 'test-clips\icon\app.ico'
$sourceHash = (Get-FileHash -LiteralPath $generated).Hash
if (!(Test-Path -LiteralPath $Output) -or (Get-FileHash -LiteralPath $Output).Hash -ne $sourceHash) {
    Copy-Item -LiteralPath $generated -Destination $Output
}
Get-FileHash -LiteralPath $Output
