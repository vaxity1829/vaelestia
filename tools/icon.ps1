# Rebuilds assets\vaelestia.ico: the logo drawn by shims\qs\components\Logo.qml on a
# dark rounded tile, so that it reads on light and dark backgrounds.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase

$root = Split-Path -Parent $PSScriptRoot
$logo = Get-Content (Join-Path $root 'shims\qs\components\Logo.qml') -Raw
# In the file's order: the star, the crescent, the body, then three sparkles.
$paths = [regex]::Matches($logo, 'path: "([^"]+)"') | ForEach-Object { [Windows.Media.Geometry]::Parse($_.Groups[1].Value) }
if ($paths.Count -ne 6) { throw "expected 6 shapes in Logo.qml, found $($paths.Count)" }

function New-Brush($hex) { New-Object Windows.Media.SolidColorBrush ([Windows.Media.ColorConverter]::ConvertFromString($hex)) }
$tile = New-Brush '#17171c'
$bright = New-Brush '#ffffff'
$soft = New-Brush '#b9b6c4'

$images = foreach ($size in 16, 20, 24, 32, 40, 48, 64, 128, 256) {
    $visual = New-Object Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $radius = $size * 0.22
    $dc.DrawRoundedRectangle($tile, $null, (New-Object Windows.Rect 0, 0, $size, $size), $radius, $radius)
    # The logo is 128 x 90.38; small sizes get less margin.
    $width = $size * $(if ($size -le 24) { 0.92 } else { 0.8 })
    $scale = $width / 128
    $dc.PushTransform((New-Object Windows.Media.TranslateTransform (($size - $width) / 2), (($size - 90.38 * $scale) / 2)))
    $dc.PushTransform((New-Object Windows.Media.ScaleTransform $scale, $scale))
    for ($i = 0; $i -lt $paths.Count; $i++) {
        $dc.DrawGeometry($(if ($i -eq 2) { $soft } else { $bright }), $null, $paths[$i])
    }
    $dc.Close()
    $bitmap = New-Object Windows.Media.Imaging.RenderTargetBitmap $size, $size, 96, 96, ([Windows.Media.PixelFormats]::Pbgra32)
    $bitmap.Render($visual)
    $encoder = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bitmap))
    $stream = New-Object IO.MemoryStream
    $encoder.Save($stream)
    [pscustomobject]@{ Size = $size; Png = $stream.ToArray() }
}

# An .ico is a directory of entries followed by the PNG images themselves.
$out = New-Object IO.MemoryStream
$w = New-Object IO.BinaryWriter $out
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$images.Count)
$offset = 6 + 16 * $images.Count
foreach ($image in $images) {
    $side = [byte]$(if ($image.Size -ge 256) { 0 } else { $image.Size })
    $w.Write($side); $w.Write($side); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32)
    $w.Write([uint32]$image.Png.Length); $w.Write([uint32]$offset)
    $offset += $image.Png.Length
}
foreach ($image in $images) { $w.Write($image.Png) }
$target = Join-Path $root 'assets\vaelestia.ico'
[IO.File]::WriteAllBytes($target, $out.ToArray())
"Wrote $target"
