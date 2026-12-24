# Makes every LiveStudio icon from logo.jpg, the supplied logo.
# Usage: powershell -ExecutionPolicy Bypass -File frontend/live/branding/make-logo.ps1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$front = "$root\frontend"

$Paper = '#FFFFFF'; $Amber = '#FFB836'; $Red = '#FF3B35'
$source = [Drawing.Bitmap][Drawing.Image]::FromFile("$PSScriptRoot\logo.jpg")
# The symbol without the name below it.
$crop = New-Object Drawing.Rectangle 300, 212, 424, 424

function Get-Color($hex) { [Drawing.ColorTranslator]::FromHtml($hex) }

function New-RoundRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); return , $p
}

function New-Mark([int]$size, [string]$state = 'normal') {
    $big = $size * 4
    $tile = New-Object Drawing.Bitmap $big, $big, ([Drawing.Imaging.PixelFormat]::Format32bppPArgb)
    $g = [Drawing.Graphics]::FromImage($tile)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'Half'; $g.SmoothingMode = 'AntiAlias'
    $attr = New-Object Drawing.Imaging.ImageAttributes; $attr.SetWrapMode('TileFlipXY')
    # Shrunk in one step per halving, or fine lines break up at 16 px.
    $picture = New-Object Drawing.Bitmap $big, $big, ([Drawing.Imaging.PixelFormat]::Format32bppPArgb)
    $h = [Drawing.Graphics]::FromImage($picture)
    $h.InterpolationMode = 'HighQualityBicubic'; $h.PixelOffsetMode = 'Half'
    $h.DrawImage($source, (New-Object Drawing.Rectangle 0, 0, $big, $big), $crop.X, $crop.Y, $crop.Width, $crop.Height, 'Pixel', $attr)
    $h.Dispose()
    $brush = New-Object Drawing.TextureBrush $picture
    $g.FillPath($brush, (New-RoundRect 0 0 $big $big ($big * 0.22)))
    if ($state -ne 'normal') {
        # Paused or live: a badge that still reads at tray size.
        $d = $big * 0.46; $at = $big - $d
        $ring = $d * 0.1
        $g.FillEllipse((New-Object Drawing.SolidBrush (Get-Color '#0B101B')), $at - $ring, $at - $ring, $d + $ring, $d + $ring)
        $fill = if ($state -eq 'paused') { $Amber } else { $Red }
        $g.FillEllipse((New-Object Drawing.SolidBrush (Get-Color $fill)), $at, $at, $d, $d)
        if ($state -eq 'paused') {
            $ink = New-Object Drawing.SolidBrush (Get-Color '#0B101B')
            $g.FillRectangle($ink, [single]($at + $d * 0.3), [single]($at + $d * 0.27), [single]($d * 0.14), [single]($d * 0.46))
            $g.FillRectangle($ink, [single]($at + $d * 0.56), [single]($at + $d * 0.27), [single]($d * 0.14), [single]($d * 0.46))
        }
    }
    $g.Dispose(); $brush.Dispose(); $picture.Dispose()
    while ($big -gt $size) {
        $big = $big / 2
        $half = New-Object Drawing.Bitmap $big, $big, ([Drawing.Imaging.PixelFormat]::Format32bppPArgb)
        $h = [Drawing.Graphics]::FromImage($half)
        $h.InterpolationMode = 'Bilinear'; $h.PixelOffsetMode = 'Half'; $h.CompositingMode = 'SourceCopy'
        $h.DrawImage($tile, (New-Object Drawing.Rectangle 0, 0, $big, $big), 0, 0, $tile.Width, $tile.Height, 'Pixel', $attr)
        $h.Dispose(); $tile.Dispose(); $tile = $half
    }
    return $tile
}

function Get-Png($bmp) {
    $m = New-Object IO.MemoryStream
    $bmp.Save($m, [Drawing.Imaging.ImageFormat]::Png)
    return , $m.ToArray()
}
function Save-Mark($path, $size, $state = 'normal') {
    $b = New-Mark $size $state
    [IO.File]::WriteAllBytes($path, (Get-Png $b)); $b.Dispose()
}

# In-app images
Save-Mark "$front\forms\images\obs.png" 256
Save-Mark "$front\forms\images\obs_paused.png" 256 paused
Save-Mark "$front\forms\images\tray_active.png" 256 active
Save-Mark "$front\forms\images\obs_macos.png" 256
Save-Mark "$front\forms\images\obs_paused_macos.png" 256 paused
Save-Mark "$front\forms\images\tray_active_macos.png" 256 active

# Windows .ico: 32-bit bitmaps for small sizes (widest support), PNG for 256
$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$images = foreach ($s in $sizes) {
    $b = New-Mark $s
    if ($s -eq 256) { $bytes = Get-Png $b } else {
        $m = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $m
        $stride = [int][Math]::Ceiling($s / 32) * 4
        $w.Write([int]40); $w.Write([int]$s); $w.Write([int]($s * 2)); $w.Write([int16]1); $w.Write([int16]32)
        $w.Write([int]0); $w.Write([int]($s * $s * 4 + $stride * $s))
        1..4 | ForEach-Object { $w.Write([int]0) }
        for ($y = $s - 1; $y -ge 0; $y--) { for ($x = 0; $x -lt $s; $x++) { $w.Write($b.GetPixel($x, $y).ToArgb()) } }
        $w.Write((New-Object byte[] ($stride * $s)))
        $bytes = $m.ToArray()
    }
    $b.Dispose(); , $bytes
}
$m = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $m
$w.Write([int16]0); $w.Write([int16]1); $w.Write([int16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $d = [byte]($sizes[$i] % 256)
    $w.Write($d); $w.Write($d); $w.Write([int16]0); $w.Write([int16]1); $w.Write([int16]32)
    $w.Write([int]$images[$i].Length); $w.Write([int]$offset); $offset += $images[$i].Length
}
foreach ($img in $images) { $w.Write([byte[]]$img) }
foreach ($p in "$front\cmake\windows\obs-studio.ico", "$root\cmake\bundle\windows\obs-studio.ico") { [IO.File]::WriteAllBytes($p, $m.ToArray()) }

# Linux and macOS icons
foreach ($s in 128, 256, 512) { Save-Mark "$front\cmake\linux\icons\obs-logo-$s.png" $s }
$set = "$front\cmake\macos\Assets.xcassets\AppIcon.appiconset"
foreach ($s in 16, 32, 128, 256, 512) { Save-Mark "$set\icon_${s}x$s.png" $s; Save-Mark "$set\icon_${s}x$s@2x.png" ($s * 2) }

function Write-BE($w, [int]$n) { $b = [BitConverter]::GetBytes($n); [Array]::Reverse($b); $w.Write($b) }
$body = New-Object IO.MemoryStream; $bw = New-Object IO.BinaryWriter $body
foreach ($e in @(@('icp4', 16), @('icp5', 32), @('ic07', 128), @('ic08', 256), @('ic09', 512), @('ic10', 1024))) {
    $b = New-Mark $e[1]; $png = Get-Png $b; $b.Dispose()
    $bw.Write([Text.Encoding]::ASCII.GetBytes($e[0])); Write-BE $bw ($png.Length + 8); $bw.Write($png)
}
$m = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $m
$w.Write([Text.Encoding]::ASCII.GetBytes('icns')); Write-BE $w ([int]$body.Length + 8); $w.Write($body.ToArray())
[IO.File]::WriteAllBytes("$root\cmake\macos\resources\AppIcon.icns", $m.ToArray())

# Scalable places hold the picture itself: the logo was supplied as an image.
$utf8 = New-Object Text.UTF8Encoding $false
function Save-Svg($path, $state) {
    $b = New-Mark 512 $state; $data = [Convert]::ToBase64String((Get-Png $b)); $b.Dispose()
    [IO.File]::WriteAllText($path, "<svg xmlns=`"http://www.w3.org/2000/svg`" xmlns:xlink=`"http://www.w3.org/1999/xlink`" viewBox=`"0 0 512 512`"><image width=`"512`" height=`"512`" xlink:href=`"data:image/png;base64,$data`"/></svg>`n", $utf8)
}
Save-Svg "$front\cmake\linux\icons\obs-logo-scalable.svg" normal
Save-Svg "$front\forms\images\obs_macos.svg" normal
Save-Svg "$front\forms\images\obs_paused_macos.svg" paused
Save-Svg "$front\forms\images\tray_active_macos.svg" active
if (Test-Path "$root\..\LiveStudio.Web\wwwroot") {
    Save-Mark "$root\..\LiveStudio.Web\wwwroot\img\mark.png" 256
    Save-Mark "$root\..\LiveStudio.Web\wwwroot\img\icon-64.png" 64
}

# Picture shown by the virtual camera while nothing is being sent
function Save-Card($path, [int]$cw, [int]$ch) {
    $b = New-Object Drawing.Bitmap $cw, $ch, ([Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.InterpolationMode = 'HighQualityBicubic'
    $g.Clear((Get-Color '#0B101B'))
    $ms = [int]($ch * 0.26)
    $font = New-Object Drawing.Font 'Segoe UI Semibold', ([single]($ch * 0.115)), ([Drawing.FontStyle]::Regular), ([Drawing.GraphicsUnit]::Pixel)
    $fmt = [Drawing.StringFormat]::GenericTypographic
    $tw = $g.MeasureString('LiveStudio', $font, 10000, $fmt)
    $gap = $ms * 0.22
    $x = ($cw - $ms - $gap - $tw.Width) / 2; $y = ($ch - $ms) / 2
    $mark = New-Mark $ms
    $g.DrawImage($mark, [int]$x, [int]$y, $ms, $ms)
    $g.DrawString('LiveStudio', $font, (New-Object Drawing.SolidBrush (Get-Color $Paper)), [single]($x + $ms + $gap), [single](($ch - $tw.Height) / 2), $fmt)
    $small = New-Object Drawing.Font 'Segoe UI', ([single]($ch * 0.04)), ([Drawing.FontStyle]::Regular), ([Drawing.GraphicsUnit]::Pixel)
    $note = 'Virtual camera is off'; $nw = $g.MeasureString($note, $small, 10000, $fmt).Width
    $g.DrawString($note, $small, (New-Object Drawing.SolidBrush (Get-Color '#A9BCCB')), [single](($cw - $nw) / 2), [single]($ch * 0.74), $fmt)
    $g.Dispose(); $b.Save($path, [Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
}
foreach ($p in "$root\plugins\win-dshow\data\placeholder.png", "$root\plugins\mac-virtualcam\src\common\data\placeholder.png", "$root\plugins\mac-virtualcam\src\dal-plugin\placeholder.png") {
    $old = [Drawing.Image]::FromFile($p); $cw = $old.Width; $ch = $old.Height; $old.Dispose()
    Save-Card $p $cw $ch
    "$cw x $ch  $p"
}

# Contact sheet for checking by eye (not part of the app)
if ($args[0]) {
    $b = New-Object Drawing.Bitmap 1000, 420
    $g = [Drawing.Graphics]::FromImage($b); $g.Clear([Drawing.Color]::White)
    $g.FillRectangle([Drawing.Brushes]::Black, 0, 300, 1000, 120)
    $x = 20; foreach ($st in 'normal', 'paused', 'active') { $g.DrawImageUnscaled((New-Mark 256 $st), $x, 20); $x += 276 }
    foreach ($row in 310, 370) { $x = 20; foreach ($s in 48, 32, 24, 20, 16) { foreach ($st in 'normal', 'paused', 'active') { $g.DrawImageUnscaled((New-Mark $s $st), $x, $row); $x += $s + 14 } } }
    $g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
    $g.DrawImage((New-Mark 16), 860, 20, 128, 128); $g.DrawImage((New-Mark 24), 860, 160, 120, 120)
    $g.Dispose(); $b.Save($args[0]); $b.Dispose()
}
