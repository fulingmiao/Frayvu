param(
    [Parameter(Mandatory=$true)][string]$Source,
    [string]$OutputFolder=(Join-Path $PSScriptRoot '..\build\media')
)
$ErrorActionPreference='Stop'
$notices=New-Object Text.StringBuilder
[void]$notices.AppendLine(@"
WinkNya Media 1.10.0
==================
WinkNya uses FFmpeg (https://ffmpeg.org/) through the replaceable
WinkNyaMedia.dll shared library. WinkNyaMedia and its FFmpeg components
are available under the GNU LGPL version 2.1 or later, without warranty.
The DLL can be rebuilt or replaced with an ABI-compatible build. Modification
and reverse engineering for debugging such modifications are permitted.
The corresponding source, exact versioned dependency archives and build
instructions are provided with the installer in WinkNya-1.10.0-source.zip.
See outputs/QingFrame/codecs. FFmpeg configure is adapted to recognize
localized MSVC compiler output. The library is configured without GPL,
nonfree components or network access.

FFmpeg 9.1                         https://ffmpeg.org/
Kvazaar 2.3.2                      https://github.com/ultravideo/kvazaar
libaom 3.15.3                      https://aomedia.googlesource.com/aom/
dav1d 1.5.5                        https://code.videolan.org/videolan/dav1d
nv-codec-headers 13.0.19.0         https://github.com/FFmpeg/nv-codec-headers
"@)
$files=@('ffmpeg-9.1\COPYING.LGPLv2.1','kvazaar-2.3.2\LICENSE',
    'libaom-3.15.3\LICENSE','libaom-3.15.3\PATENTS','dav1d-1.5.5\COPYING')
$headers='nv-codec-headers-n13.0.19.0\include\ffnvcodec'
foreach($item in Get-ChildItem -LiteralPath (Join-Path $Source $headers) -Filter '*.h' | Sort-Object Name){
    $files+=Join-Path $headers $item.Name
}
foreach($file in $files){
    $body=[IO.File]::ReadAllText((Join-Path $Source $file))
    if($file.EndsWith('.h')){
        $body=[regex]::Match($body,'(?s)/\*.*?\*/').Value
    }
    if($body.Length -lt 100){throw "Missing notice in $file"}
    [void]$notices.AppendLine()
    [void]$notices.AppendLine("----- $file -----")
    [void]$notices.AppendLine($body.Trim())
}
$dest=[IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputFolder))
[IO.File]::WriteAllText((Join-Path $dest.FullName 'ThirdParty.txt'),$notices.ToString(),[Text.UTF8Encoding]::new($true))
