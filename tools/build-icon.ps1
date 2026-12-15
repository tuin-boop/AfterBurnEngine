# Encode the user's existing logo as a Windows ICO; preserve its proportions.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$root=Split-Path $PSScriptRoot -Parent
$logo=[Drawing.Bitmap]::FromFile((Join-Path $root 'win32/afterburn-logo.png'))
$frames=@()
try{
 foreach($size in 16,24,32,48,64){
  $bitmap=New-Object Drawing.Bitmap($size,$size)
  $graphics=[Drawing.Graphics]::FromImage($bitmap)
  $graphics.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
  $factor=[Math]::Min($size/$logo.Width,$size/$logo.Height)
  $w=[int][Math]::Round($logo.Width*$factor);$h=[int][Math]::Round($logo.Height*$factor)
  $graphics.DrawImage($logo,[int](($size-$w)/2),[int](($size-$h)/2),$w,$h);$graphics.Dispose()
  $stream=[IO.MemoryStream]::new();$writer=[IO.BinaryWriter]::new($stream)
  foreach($v in 40,$size,($size*2)){$writer.Write([int]$v)}
  $writer.Write([ushort]1);$writer.Write([ushort]32)
  foreach($v in 0,($size*$size*4),0,0,0,0){$writer.Write([int]$v)}
  $maskStride=[int]([Math]::Ceiling($size/32)*4);$mask=New-Object byte[] ($maskStride*$size)
  for($y=$size-1;$y -ge 0;$y--){for($x=0;$x -lt $size;$x++){
   $pixel=$bitmap.GetPixel($x,$y)
   $writer.Write([byte]$pixel.B);$writer.Write([byte]$pixel.G);$writer.Write([byte]$pixel.R);$writer.Write([byte]$pixel.A)
   if($pixel.A -lt 128){$mi=($size-1-$y)*$maskStride+[int][Math]::Floor($x/8);$mask[$mi]=$mask[$mi] -bor (128 -shr ($x%8))}
  }}
  $writer.Write($mask);$writer.Flush();$frames+=,@($size,$stream.ToArray());$writer.Dispose();$bitmap.Dispose()
 }
}finally{$logo.Dispose()}
$stream=[IO.File]::Create((Join-Path $root 'win32/afterburn.ico'));$writer=[IO.BinaryWriter]::new($stream)
try{
 $writer.Write([ushort]0);$writer.Write([ushort]1);$writer.Write([ushort]$frames.Count);$offset=6+16*$frames.Count
 foreach($frame in $frames){
  $writer.Write([byte]$frame[0]);$writer.Write([byte]$frame[0]);$writer.Write([ushort]0);$writer.Write([ushort]1);$writer.Write([ushort]32)
  $writer.Write([int]$frame[1].Length);$writer.Write([int]$offset);$offset+=$frame[1].Length
 }
 foreach($frame in $frames){$writer.Write([byte[]]$frame[1])}
}finally{$writer.Dispose()}
Write-Output 'Afterburn icon: 16/24/32/48/64 pixels, alpha transparency preserved'
