param(
    [string]$OutputPath = "apps/shared/icons/nebula.ico",
    [string]$SourcePath = "apps/shared/icons/nebula-app.png"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$resolvedOutput = Join-Path $projectRoot $OutputPath
$resolvedSource = Join-Path $projectRoot $SourcePath
$outputDirectory = Split-Path -Parent $resolvedOutput
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

Add-Type -AssemblyName System.Drawing
if (-not (Test-Path -LiteralPath $resolvedSource)) {
    throw "Transparent icon source not found: $resolvedSource"
}
$sourceBitmap = New-Object System.Drawing.Bitmap($resolvedSource)

function New-IconPng([int]$size) {
    $bitmap = New-Object System.Drawing.Bitmap(
        $size, $size,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $graphics.CompositingMode =
        [System.Drawing.Drawing2D.CompositingMode]::SourceCopy
    $graphics.CompositingQuality =
        [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $graphics.InterpolationMode =
        [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.PixelOffsetMode =
        [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $graphics.Clear([System.Drawing.Color]::Transparent)

    $destination = New-Object System.Drawing.Rectangle(
        0, 0, $size, $size)
    $attributes = New-Object System.Drawing.Imaging.ImageAttributes
    $attributes.SetWrapMode(
        [System.Drawing.Drawing2D.WrapMode]::TileFlipXY)
    $graphics.DrawImage(
        $sourceBitmap,
        $destination,
        0, 0, $sourceBitmap.Width, $sourceBitmap.Height,
        [System.Drawing.GraphicsUnit]::Pixel,
        $attributes)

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
    $attributes.Dispose()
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
$sourceBitmap.Dispose()

Write-Host "Application icon generated: $resolvedOutput"
