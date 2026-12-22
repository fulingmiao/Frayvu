# Build-only dependency: WiX Toolset 3.14.1 binaries. No bootstrapper or download.
param(
    [Parameter(Mandatory=$true)][string]$CompilerFolder,
    [string]$Exe,
    [string]$Output,
    [string]$Version='1.10.0'
)
$ErrorActionPreference='Stop'
$project=Split-Path -Parent $PSScriptRoot
if(!$Exe) { $Exe=Join-Path $project 'build\WinkNya.exe' }
if(!$Output) { $Output=Join-Path $project "build\WinkNya-$Version-x64.msi" }
$exePath=(Resolve-Path -LiteralPath $Exe).Path
$appDir=Split-Path -Parent $exePath
$media=(Resolve-Path -LiteralPath (Join-Path $appDir 'WinkNyaMedia.dll')).Path
$licenses=(Resolve-Path -LiteralPath (Join-Path $appDir 'ThirdParty.txt')).Path
$mediaInfo=[Diagnostics.FileVersionInfo]::GetVersionInfo($media)
if($mediaInfo.ProductVersion -ne $Version -or $mediaInfo.InternalName -ne 'WinkNyaMedia'){
    throw 'The codec library and recorder versions must match.'
}
$tools=(Resolve-Path -LiteralPath $CompilerFolder).Path
$msi=[IO.Path]::GetFullPath($Output)
if([IO.Path]::GetExtension($msi) -ne '.msi'){throw 'Output must be an MSI file'}
$compiled=[Diagnostics.FileVersionInfo]::GetVersionInfo($exePath)
if($compiled.ProductVersion -ne $Version -or $compiled.InternalName -ne 'WinkNya') {
    throw "Please build the release executable for version $Version."
}
$folder=Split-Path -Parent $msi
[void][IO.Directory]::CreateDirectory($folder)
$staging=Join-Path $folder ('.wix-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($staging)
$object=Join-Path $staging 'setup.wixobj'
$payload=Join-Path $staging 'setup.msi'
$icon=Join-Path $project 'src\app.ico'
$logo=Join-Path $staging 'setup.ico'
try {
    # Windows Installer takes an icon by position in the ICO directory. Give
    # the welcome dialog one high-resolution image to downscale at any DPI.
    $icons=[IO.File]::ReadAllBytes($icon)
    $count=[BitConverter]::ToUInt16($icons,4)
    for($i=0;$i -lt $count;$i++){
        $offset=6+16*$i
        if($icons[$offset] -ne 64){continue}
        $size=[BitConverter]::ToInt32($icons,$offset+8)
        $start=[BitConverter]::ToInt32($icons,$offset+12)
        $layer=[byte[]]::new(22+$size)
        $layer[2]=1
        $layer[4]=1
        [Array]::Copy($icons,$offset,$layer,6,12)
        $layer[18]=22
        [Array]::Copy($icons,$start,$layer,22,$size)
        [IO.File]::WriteAllBytes($logo,$layer)
        break
    }
    if(!(Test-Path -LiteralPath $logo -PathType Leaf)){throw 'Missing the 64-pixel application icon.'}
    & (Join-Path $tools 'candle.exe') -nologo -arch x64 "-dExe=$exePath" "-dMedia=$media" "-dLicenses=$licenses" "-dIcon=$icon" "-dLogo=$logo" "-dVersion=$Version" -out $object (Join-Path $PSScriptRoot 'QingFrame.wxs')
    if ($LASTEXITCODE -ne 0) {throw 'candle failed'}
    & (Join-Path $tools 'light.exe') -nologo -spdb -cultures:zh-CN -ext (Join-Path $tools 'WixUIExtension.dll') -out $payload $object
    if ($LASTEXITCODE -ne 0) {throw 'light failed'}
    [IO.File]::Copy($payload,$msi,$true)
    Get-FileHash -Algorithm SHA256 -LiteralPath $msi
} finally {
    foreach($file in @($object,$payload,$logo)) {
        if(Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
    }
    if([IO.Directory]::GetFileSystemEntries($staging).Length -eq 0) { [IO.Directory]::Delete($staging) }
}
