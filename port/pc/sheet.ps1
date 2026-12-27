param($d,$out,[int]$cols,[int]$step=1,[int]$W=320,[int]$H=181)
Add-Type -AssemblyName System.Drawing
$f=@(Get-ChildItem "$d\*.bmp"|sort Name); $f=@(for($i=0;$i -lt $f.Count;$i+=$step){$f[$i]})
$rows=[math]::Ceiling($f.Count/$cols); $b=New-Object Drawing.Bitmap ($W*$cols),($H*$rows); $g=[Drawing.Graphics]::FromImage($b)
$font=New-Object Drawing.Font 'Consolas',11
for($i=0;$i -lt $f.Count;$i++){ $x=($i%$cols)*$W;$y=[math]::Floor($i/$cols)*$H;$im=[Drawing.Image]::FromFile($f[$i].FullName);$g.DrawImage($im,$x,$y,$W,$H);$im.Dispose();$g.DrawString($f[$i].BaseName,$font,[Drawing.Brushes]::Yellow,$x,$y)}
$b.Save($out,[Drawing.Imaging.ImageFormat]::Png)
