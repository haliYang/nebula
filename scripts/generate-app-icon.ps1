param(
    [string]$OutputPath = "apps/shared/icons/nebula.ico"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$resolvedOutput = Join-Path $projectRoot $OutputPath
$outputDirectory = Split-Path -Parent $resolvedOutput
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

Add-Type -AssemblyName System.Drawing

function New-IconPng([int]$size) {
    $bitmap = New-Object System.Drawing.Bitmap($size, $size)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $graphics.TextRenderingHint =
        [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $graphics.Clear([System.Drawing.Color]::Transparent)

    $margin = [Math]::Max(1.0, $size * 0.055)
    $diameter = $size - 2.0 * $margin
    $radius = [Math]::Max(2.0, $size * 0.205)
    $rect = New-Object System.Drawing.RectangleF(
        [single]$margin, [single]$margin,
        [single]$diameter, [single]$diameter)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $diameterArc = 2.0 * $radius
    $path.AddArc($rect.X, $rect.Y, $diameterArc, $diameterArc, 180, 90)
    $path.AddArc($rect.Right - $diameterArc, $rect.Y,
        $diameterArc, $diameterArc, 270, 90)
    $path.AddArc($rect.Right - $diameterArc, $rect.Bottom - $diameterArc,
        $diameterArc, $diameterArc, 0, 90)
    $path.AddArc($rect.X, $rect.Bottom - $diameterArc,
        $diameterArc, $diameterArc, 90, 90)
    $path.CloseFigure()

    $gradient = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        $rect,
        [System.Drawing.ColorTranslator]::FromHtml("#2B2D32"),
        [System.Drawing.ColorTranslator]::FromHtml("#111214"),
        45.0)
    $graphics.FillPath($gradient, $path)
    $border = New-Object System.Drawing.Pen(
        [System.Drawing.ColorTranslator]::FromHtml("#3B3D42"),
        [single][Math]::Max(0.7, $size / 128.0))
    $graphics.DrawPath($border, $path)

    $fontSize = [single]($size * 0.49)
    $font = New-Object System.Drawing.Font(
        "Segoe UI", $fontSize,
        [System.Drawing.FontStyle]::Bold,
        [System.Drawing.GraphicsUnit]::Pixel)
    $brush = New-Object System.Drawing.SolidBrush(
        [System.Drawing.ColorTranslator]::FromHtml("#F7F7F5"))
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = [System.Drawing.StringAlignment]::Center
    $format.LineAlignment = [System.Drawing.StringAlignment]::Center
    $textRect = New-Object System.Drawing.RectangleF(
        0, [single](-$size * 0.01), [single]$size, [single]$size)
    $graphics.DrawString("N", $font, $brush, $textRect, $format)

    $dotSize = [single][Math]::Max(2.0, $size * 0.09)
    $dotBrush = New-Object System.Drawing.SolidBrush(
        [System.Drawing.ColorTranslator]::FromHtml("#73D5B0"))
    $graphics.FillEllipse(
        $dotBrush,
        [single]($size * 0.72), [single]($size * 0.70),
        $dotSize, $dotSize)

    # ICO 的 BMP 载荷使用 32 位 BGRA 像素和 1 位 AND 掩码。相比只写
    # PNG 图层，这种格式能被 Windows 资源管理器和旧版任务栏完整识别。
    $maskStride = [int]([Math]::Floor(($size + 31) / 32) * 4)
    $pixelBytes = $size * $size * 4
    $maskBytes = $maskStride * $size
    $stream = New-Object System.IO.MemoryStream
    $dibWriter = New-Object System.IO.BinaryWriter($stream)
    $dibWriter.Write([uint32]40)
    $dibWriter.Write([int32]$size)
    $dibWriter.Write([int32]($size * 2))
    $dibWriter.Write([uint16]1)
    $dibWriter.Write([uint16]32)
    $dibWriter.Write([uint32]0)
    $dibWriter.Write([uint32]($pixelBytes + $maskBytes))
    $dibWriter.Write([int32]0)
    $dibWriter.Write([int32]0)
    $dibWriter.Write([uint32]0)
    $dibWriter.Write([uint32]0)

    for ($y = $size - 1; $y -ge 0; --$y) {
        for ($x = 0; $x -lt $size; ++$x) {
            $pixel = $bitmap.GetPixel($x, $y)
            $dibWriter.Write([byte]$pixel.B)
            $dibWriter.Write([byte]$pixel.G)
            $dibWriter.Write([byte]$pixel.R)
            $dibWriter.Write([byte]$pixel.A)
        }
    }
    $zeroMask = [byte[]]::new($maskBytes)
    $dibWriter.Write($zeroMask)
    $dibWriter.Flush()
    $bytes = $stream.ToArray()

    $dibWriter.Dispose()
    $stream.Dispose()
    $dotBrush.Dispose()
    $format.Dispose()
    $brush.Dispose()
    $font.Dispose()
    $border.Dispose()
    $gradient.Dispose()
    $path.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
    return $bytes
}

$sizes = @(16, 24, 32, 48, 64, 128, 256)
$images = New-Object 'System.Collections.Generic.List[byte[]]'
foreach ($size in $sizes) {
    $images.Add([byte[]](New-IconPng $size))
}

$stream = New-Object System.IO.MemoryStream
$writer = New-Object System.IO.BinaryWriter($stream)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$images.Count)

$offset = 6 + 16 * $images.Count
for ($index = 0; $index -lt $images.Count; ++$index) {
    $size = $sizes[$index]
    $dimensionByte = if ($size -eq 256) { [byte]0 } else { [byte]$size }
    $writer.Write($dimensionByte)
    $writer.Write($dimensionByte)
    $writer.Write([byte]0)
    $writer.Write([byte]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([uint32]$images[$index].Length)
    $writer.Write([uint32]$offset)
    $offset += $images[$index].Length
}
foreach ($image in $images) {
    $writer.Write([byte[]]$image)
}

$writer.Flush()
[System.IO.File]::WriteAllBytes($resolvedOutput, $stream.ToArray())
$writer.Dispose()
$stream.Dispose()

Write-Host "Application icon generated: $resolvedOutput"
