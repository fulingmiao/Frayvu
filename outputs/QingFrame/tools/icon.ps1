# Regenerate the original multi-resolution Windows icon. No external assets.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
function New-IconLayer([int]$Pixels) {
    $image = [Drawing.Bitmap]::new($Pixels,$Pixels,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($image)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform($Pixels/256.0,$Pixels/256.0)
    $box = [Drawing.Drawing2D.GraphicsPath]::new()
    $box.AddArc(6,6,124,124,180,90)
    $box.AddArc(126,6,124,124,270,90)
    $box.AddArc(126,126,124,124,0,90)
    $box.AddArc(6,126,124,124,90,90)
    $box.CloseFigure()
    $gradient = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,256,256),[Drawing.Color]::FromArgb(27,190,155),[Drawing.Color]::FromArgb(0,100,95),65.0)
    $g.FillPath($gradient,$box)
    $pen = [Drawing.Pen]::new([Drawing.Color]::White,17)
    $pen.StartCap = 'Round'
    $pen.EndCap = 'Round'
    $arc = [Drawing.Drawing2D.GraphicsPath]::new()
    $arc.AddLine(54,117,54,90)
    $arc.AddArc(54,54,72,72,180,90)
    $arc.AddLine(90,54,129,54)
    $g.DrawPath($pen,$arc)
    $g.TranslateTransform(128,128)
    $g.RotateTransform(180)
    $g.TranslateTransform(-128,-128)
    $g.DrawPath($pen,$arc)
    $g.ResetTransform()
    $g.ScaleTransform($Pixels/256.0,$Pixels/256.0)
    $g.FillEllipse([Drawing.Brushes]::White,87,87,82,82)
    $sun = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(255,211,141))
    $g.FillEllipse($sun,179,45,34,34)
    $bytes = [IO.MemoryStream]::new()
    $image.Save($bytes,[Drawing.Imaging.ImageFormat]::Png)
    $result = $bytes.ToArray()
    foreach ($item in $arc,$box,$pen,$gradient,$sun,$g,$image,$bytes) { $item.Dispose() }
    return ,$result
}
$all = @(16,20,24,32,40,48,64,128,256)
$entries = @()
$stream = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($stream)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$all.Length)
$offset = 6+16*$all.Length
foreach ($n in $all) {
    $data = New-IconLayer $n
    $entries += ,$data
    $writer.Write([byte]($n % 256))
    $writer.Write([byte]($n % 256))
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([int]$data.Length)
    $writer.Write([int]$offset)
    $offset += $data.Length
}
foreach ($data in $entries) { $writer.Write([byte[]]$data) }
[IO.File]::WriteAllBytes((Join-Path $PSScriptRoot '..\src\app.ico'),$stream.ToArray())
$writer.Dispose()
$stream.Dispose()

