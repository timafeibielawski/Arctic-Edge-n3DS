# Makes the program's icon from the picture in the user's own game image: icon48.png, icon24.png, preview.png.
# The results hold game artwork: for private use, never commit or share them.
param([string]$dir, [string]$picture) # picture: PSP_GAME/ICON0.PNG of the game, 144x80
Add-Type -AssemblyName System.Drawing
$src = [Drawing.Bitmap]::FromFile($picture)
foreach ($s in 48, 24) {
    $o = New-Object Drawing.Bitmap $s, $s
    $g = [Drawing.Graphics]::FromImage($o); $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'
    # the logo is wider than an icon: all of it, with the background mirrored above and below
    $a = New-Object Drawing.Imaging.ImageAttributes; $a.SetWrapMode('TileFlipXY')
    $g.DrawImage($src, (New-Object Drawing.Rectangle 0, 0, $s, $s), 10, -8, 124, 96, 'Pixel', $a)
    $g.Dispose(); $o.Save("$dir/icon$s.png"); $o.Dispose()
}
$src.Dispose()
$p = New-Object Drawing.Bitmap 700, 384; $g = [Drawing.Graphics]::FromImage($p); $g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
$i = [Drawing.Image]::FromFile("$dir/icon48.png"); $g.DrawImage($i, 0, 0, 384, 384); $g.DrawImage($i, 400, 220, 48, 48); $i.Dispose()
$i = [Drawing.Image]::FromFile("$dir/icon24.png"); $g.DrawImage($i, 400, 0, 192, 192); $i.Dispose()
$g.Dispose(); $p.Save("$dir/preview.png")
