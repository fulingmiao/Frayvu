param([string]$Out = "$PSScriptRoot\..\src\app.ico")
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
function New-RoundedShape([float]$X,[float]$Y,[float]$W,[float]$H,[float]$Radius) {
    $r=$Radius*2
    $p=[Drawing.Drawing2D.GraphicsPath]::new()
    $p.AddArc($X,$Y,$r,$r,180,90)
    $p.AddArc(($X+$W-$r),$Y,$r,$r,270,90)
    $p.AddArc(($X+$W-$r),($Y+$H-$r),$r,$r,0,90)
    $p.AddArc($X,($Y+$H-$r),$r,$r,90,90)
    $p.CloseFigure()
    return $p
}
$sizes=16,20,24,32,40,48,64,96,128,256
$images=@()
foreach($n in $sizes) {
    $bmp=[Drawing.Bitmap]::new($n,$n,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g=[Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode=[Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.ScaleTransform($n/100.0,$n/100.0)
    $shape=New-RoundedShape 2 2 96 96 26
    $fill=[Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Point]::new(4,0),[Drawing.Point]::new(74,96),
        [Drawing.Color]::FromArgb(49,130,254),[Drawing.Color]::FromArgb(18,80,206))
    $g.FillPath($fill,$shape)
    $fill.Dispose()
    $shape.Dispose()
    foreach($i in 0,1,2) {
        $h=if($i -eq 1){59}else{32}
        $center=50
        $shape=New-RoundedShape (23+21*$i) ($center-$h/2) 12 $h 6
        $a=if($i -eq 0){174}else{255}
        $fill=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb($a,255,255,255))
        $g.FillPath($fill,$shape)
        $fill.Dispose()
        $shape.Dispose()
    }
    $g.Dispose()
    $ms=[IO.MemoryStream]::new()
    $bmp.Save($ms,[Drawing.Imaging.ImageFormat]::Png)
    $images+=,($ms.ToArray())
    $ms.Dispose()
    $bmp.Dispose()
}
$bw=[IO.BinaryWriter]::new([IO.File]::Create($Out))
try {
    $bw.Write([uint16]0);$bw.Write([uint16]1);$bw.Write([uint16]$sizes.Count)
    $offset=6+16*$sizes.Count
    for($i=0;$i -lt $sizes.Count;$i++) {
        $n=[byte]($sizes[$i] % 256)
        $bw.Write($n);$bw.Write($n);$bw.Write([uint16]0)
        $bw.Write([uint16]1);$bw.Write([uint16]32)
        $bw.Write([int]$images[$i].Length);$bw.Write([int]$offset)
        $offset+=$images[$i].Length
    }
    foreach($image in $images){$bw.Write([byte[]]$image)}
}finally{$bw.Dispose()}
