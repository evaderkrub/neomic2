# Package the Studio artwork at native Windows shell and display scaling sizes.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$iconDir = Join-Path $PSScriptRoot '../assets/icons'
$out = Join-Path $iconDir 'app.ico'
$sizes = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256
$images = @()
$source = [System.Drawing.Bitmap]::FromFile((Join-Path $iconDir 'mic2-studio.png'))
try {
    foreach ($size in $sizes) {
        $frame = [System.Drawing.Bitmap]::new($size, $size)
        $graphics = [System.Drawing.Graphics]::FromImage($frame)
        $stream = [System.IO.MemoryStream]::new()
        try {
            $graphics.InterpolationMode = 'HighQualityBicubic'
            $graphics.PixelOffsetMode = 'Half'
            $graphics.DrawImage($source, 0, 0, $size, $size)
            $frame.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
            $images += , $stream.ToArray()
        } finally {
            $stream.Dispose()
            $graphics.Dispose()
            $frame.Dispose()
        }
    }
} finally {
    $source.Dispose()
}
# ICO container with PNG-compressed entries (supported since Windows Vista).
$file = New-Object System.IO.MemoryStream
$w = New-Object System.IO.BinaryWriter $file
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $dim = if ($sizes[$i] -ge 256) { 0 } else { $sizes[$i] }
    $w.Write([Byte]$dim); $w.Write([Byte]$dim); $w.Write([Byte]0); $w.Write([Byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32)
    $w.Write([UInt32]$images[$i].Length); $w.Write([UInt32]$offset)
    $offset += $images[$i].Length
}
foreach ($image in $images) { $w.Write($image) }
[System.IO.File]::WriteAllBytes($out, $file.ToArray())
"Wrote $out"
