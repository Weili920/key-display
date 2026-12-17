# Draws res\app.ico: a dark rounded square with an amber key cap marked K, as PNG images from 16 to
# 256 px.
# Rerun after changing the design, then rebuild.
#   powershell -ExecutionPolicy Bypass -File tools\make-icon.ps1
# ASCII-only on purpose: PowerShell 5.1 reads a BOM-less .ps1 as the ANSI codepage.
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$sizes = 16, 20, 24, 32, 40, 48, 64, 256
$pngs = New-Object 'System.Collections.Generic.List[byte[]]'

function P([single]$x, [single]$y) { New-Object System.Drawing.PointF ($x * $script:w), ($y * $script:w) }

foreach ($s in $sizes) {
    $bmp = New-Object System.Drawing.Bitmap $s, $s, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

    # Rounded square filling the image, corner radius ~23%.
    $script:w = [single]$s
    $w = $script:w
    $r = $w * 0.23
    $d = 2 * $r
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddArc(0, 0, $d, $d, 180, 90)
    $path.AddArc($w - $d, 0, $d, $d, 270, 90)
    $path.AddArc($w - $d, $w - $d, $d, $d, 0, 90)
    $path.AddArc(0, $w - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $rect = New-Object System.Drawing.RectangleF 0, 0, $w, $w
    $top = [System.Drawing.ColorTranslator]::FromHtml('#3b404c')
    $bottom = [System.Drawing.ColorTranslator]::FromHtml('#1b1e25')
    $fill = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, $top, $bottom, ([single]60)
    $g.FillPath($fill, $path)

    # An amber key cap: the base, a lighter top, and a dark K (not under 20 px).
    function Round([single]$x, [single]$y, [single]$cw, [single]$ch, [single]$cr) {
        $p = New-Object System.Drawing.Drawing2D.GraphicsPath
        $d2 = 2 * $cr
        $p.AddArc($x, $y, $d2, $d2, 180, 90); $p.AddArc($x + $cw - $d2, $y, $d2, $d2, 270, 90)
        $p.AddArc($x + $cw - $d2, $y + $ch - $d2, $d2, $d2, 0, 90); $p.AddArc($x, $y + $ch - $d2, $d2, $d2, 90, 90)
        $p.CloseFigure()
        return $p
    }
    $base = New-Object System.Drawing.SolidBrush ([System.Drawing.ColorTranslator]::FromHtml('#c98a10'))
    $top = New-Object System.Drawing.SolidBrush ([System.Drawing.ColorTranslator]::FromHtml('#ffc440'))
    $g.FillPath($base, (Round (0.2 * $w) (0.22 * $w) (0.6 * $w) (0.6 * $w) (0.12 * $w)))
    $g.FillPath($top, (Round (0.25 * $w) (0.2 * $w) (0.5 * $w) (0.5 * $w) (0.09 * $w)))
    if ($s -ge 20) {
        $font = New-Object System.Drawing.Font 'Segoe UI', ([single](0.34 * $w)), ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
        $fmt = New-Object System.Drawing.StringFormat
        $fmt.Alignment = [System.Drawing.StringAlignment]::Center
        $fmt.LineAlignment = [System.Drawing.StringAlignment]::Center
        $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
        $ink = New-Object System.Drawing.SolidBrush ([System.Drawing.ColorTranslator]::FromHtml('#2a1d00'))
        $g.DrawString('K', $font, $ink, (New-Object System.Drawing.RectangleF ([single](0.25 * $w)), ([single](0.2 * $w)), ([single](0.5 * $w)), ([single](0.5 * $w))), $fmt)
    }
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    $pngs.Add($ms.ToArray())
}

# ICO: header, one 16-byte entry per image, then the PNG data.
$out = New-Object System.IO.MemoryStream
$bw = New-Object System.IO.BinaryWriter $out
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $px = [byte]($sizes[$i] % 256)   # 256 is written as 0
    $bw.Write($px); $bw.Write($px); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([uint16]1); $bw.Write([uint16]32)
    $bw.Write([uint32]$pngs[$i].Length); $bw.Write([uint32]$offset)
    $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Flush()
New-Item -ItemType Directory -Force -Path (Join-Path $root "res") | Out-Null
$ico = Join-Path $root "res\app.ico"
[System.IO.File]::WriteAllBytes($ico, $out.ToArray())
Write-Host "Wrote $ico ($([math]::Round($out.Length / 1KB)) KB)"
