# Build-only dependency: WiX Toolset 3.14.1 binaries. No bootstrapper or download.
param(
    [Parameter(Mandatory=$true)][string]$CompilerFolder,
    [string]$Exe,
    [string]$Output,
    [string]$Version='1.3.0'
)
$ErrorActionPreference='Stop'
$project=Split-Path -Parent $PSScriptRoot
if(!$Exe) { $Exe=Join-Path $project 'build\QingFrame.exe' }
if(!$Output) { $Output=Join-Path $project "build\QingFrame-$Version-x64.msi" }
$exePath=(Resolve-Path -LiteralPath $Exe).Path
$tools=(Resolve-Path -LiteralPath $CompilerFolder).Path
$msi=[IO.Path]::GetFullPath($Output)
if([IO.Path]::GetExtension($msi) -ne '.msi'){throw 'Output must be an MSI file'}
$compiled=[Diagnostics.FileVersionInfo]::GetVersionInfo($exePath)
if($compiled.ProductVersion -ne $Version -or $compiled.InternalName -ne 'QingFrame') {
    throw "Please build the release executable for version $Version."
}
$folder=Split-Path -Parent $msi
[void][IO.Directory]::CreateDirectory($folder)
$staging=Join-Path $folder ('.wix-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($staging)
$object=Join-Path $staging 'setup.wixobj'
$payload=Join-Path $staging 'setup.msi'
$icon=Join-Path $project 'src\app.ico'
try {
    & (Join-Path $tools 'candle.exe') -nologo -arch x64 "-dExe=$exePath" "-dIcon=$icon" "-dVersion=$Version" -out $object (Join-Path $PSScriptRoot 'QingFrame.wxs')
    if ($LASTEXITCODE -ne 0) {throw 'candle failed'}
    & (Join-Path $tools 'light.exe') -nologo -spdb -cultures:zh-CN -ext (Join-Path $tools 'WixUIExtension.dll') -out $payload $object
    if ($LASTEXITCODE -ne 0) {throw 'light failed'}
    [IO.File]::Copy($payload,$msi,$true)
    Get-FileHash -Algorithm SHA256 -LiteralPath $msi
} finally {
    foreach($file in @($object,$payload)) {
        if(Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
    }
    if([IO.Directory]::GetFileSystemEntries($staging).Length -eq 0) { [IO.Directory]::Delete($staging) }
}
