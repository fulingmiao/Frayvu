# Use a short ASCII directory without spaces for the MSYS/Visual Studio toolchain.
param(
    [Parameter(Mandatory=$true)][string]$WorkFolder,
    [string]$ArchiveFolder=(Join-Path $PSScriptRoot '..\..\..\vendor'),
    [string]$OutputFolder=(Join-Path $PSScriptRoot '..\build\media')
)
$ErrorActionPreference='Stop'
$WorkFolder=[IO.Path]::GetFullPath($WorkFolder)
$ArchiveFolder=[IO.Path]::GetFullPath($ArchiveFolder)
$OutputFolder=[IO.Path]::GetFullPath($OutputFolder)
if($WorkFolder -notmatch '^[a-zA-Z]:\\[\w.\\-]+$' -or $WorkFolder -match '[^\x20-\x7e]'){
    throw 'Use a simple local working path such as C:\winknya-deps'
}
$urls=[ordered]@{
'ffmpeg-9.1.tar.xz'='https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz'
'libaom-3.15.3.tar.gz'='https://storage.googleapis.com/aom-releases/libaom-3.15.3.tar.gz'
'make-4.4.1-3.tar.zst'='https://repo.msys2.org/msys/x86_64/make-4.4.1-3-x86_64.pkg.tar.zst'
'nasm-2.16.03.zip'='https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/win64/nasm-2.16.03-win64.zip'
'kvazaar-2.3.2.tar.gz'='https://codeload.github.com/ultravideo/kvazaar/tar.gz/refs/tags/v2.3.2'
'nv-codec-headers-13.0.19.0.tar.gz'='https://codeload.github.com/FFmpeg/nv-codec-headers/tar.gz/refs/tags/n13.0.19.0'
'dav1d-1.5.5.tar.xz'='https://downloads.videolan.org/pub/videolan/dav1d/1.5.5/dav1d-1.5.5.tar.xz'
}
$hash=@{
'dav1d-1.5.5.tar.xz'='CA96B1D0BA3F01F55DE7231D775892B64994BA061AAEEAAA4F662A390B3ABF9E'
'ffmpeg-9.1.tar.xz'='1A4D394AE63D190A526CD052EB4415C156B5C5E2DF37EFAB41A7DE0B8FDE2433'
'kvazaar-2.3.2.tar.gz'='DDD0038696631CA5368D8E40EFEE36D2BBB805854B9B1DDA8B12EA9B397EA951'
'libaom-3.15.3.tar.gz'='12C01DC731ED7B5A999E28120B45BF58A002BA3435A4BA2CFBC1E084A27C9C04'
'make-4.4.1-3.tar.zst'='AF0BDBA17F06FE037F0194069ADAA31A8FE45F1A11381501896AEA1FAE37BD5D'
'nv-codec-headers-13.0.19.0.tar.gz'='86D15D1A7C0AC73A0EAFDFC57BEBFEBA7DA8264595BF531CF4D8DB1C22940116'
'nasm-2.16.03.zip'='3EE4782247BCB874378D02F7EAB4E294A84D3D15F3F6EE2DE2F47A46AA7226E6'
}
[void][IO.Directory]::CreateDirectory($WorkFolder)
foreach($file in $urls.Keys){
    $p=Join-Path $ArchiveFolder $file
    if(!(Test-Path -LiteralPath $p -PathType Leaf)){$p=Join-Path $WorkFolder $file}
    if(!(Test-Path -LiteralPath $p -PathType Leaf)){
        Write-Host "Fetching $file"
        curl.exe -fLsS --max-time 300 --connect-timeout 15 --retry 2 -o "$p.incoming" $urls[$file]
        if($LASTEXITCODE -or (Get-FileHash -LiteralPath "$p.incoming" -Algorithm SHA256).Hash -ne $hash[$file]){
            throw "Could not verify $file"
        }
        Move-Item -LiteralPath "$p.incoming" -Destination $p
    }
    if((Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash -ne $hash[$file]){throw "Hash mismatch for $file"}
    if($file.StartsWith('make-')){tar.exe -C $WorkFolder -xf $p usr/bin/make.exe}
    else{tar.exe -C $WorkFolder -xf $p}
    if($LASTEXITCODE){throw "Extraction failed for $file"}
}
foreach($lib in 'msys-2.0.dll','msys-iconv-2.dll','msys-intl-8.dll'){
    Copy-Item -LiteralPath "$env:ProgramFiles\Git\usr\bin\$lib" -Destination "$WorkFolder\usr\bin" -Force
}
if(!(Test-Path -LiteralPath "$WorkFolder\meson-tools\meson-1.9.1.dist-info")){
    py -m pip install --target "$WorkFolder\meson-tools" --no-warn-script-location meson==1.9.1
    if($LASTEXITCODE){throw 'Meson installation failed'}
}
foreach($file in 'env.cmd','core.cmd','dav.cmd','codecs.cmd','pkg-lite','build-ff.sh'){
    # Keep shell scripts in LF format even when the checkout used CRLF.
    $data=[IO.File]::ReadAllText((Join-Path $PSScriptRoot $file)).Replace([string][char]13,'')
    [IO.File]::WriteAllText((Join-Path $WorkFolder $file),$data,[Text.UTF8Encoding]::new($false))
}
foreach($task in 'dav.cmd','core.cmd','codecs.cmd'){
    Write-Host "Running $task in $WorkFolder"
    & (Join-Path $WorkFolder $task)
    if($LASTEXITCODE){throw "$task failed with code $LASTEXITCODE, see logs in $WorkFolder"}
}
& (Join-Path $PSScriptRoot 'link.cmd') "$WorkFolder\stage" $OutputFolder
if($LASTEXITCODE){throw 'WinkNyaMedia link failed'}
& (Join-Path $PSScriptRoot 'notices.ps1') -Source $WorkFolder -OutputFolder $OutputFolder
Write-Host "Built $OutputFolder\WinkNyaMedia.dll"
