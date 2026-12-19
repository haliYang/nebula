param(
    [Parameter(Mandatory = $true)]
    [string]$InputPath,

    [string]$OutputPath = "apps/shared/icons/nebula-app.png",

    [int]$OutputSize = 512
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$resolvedInput = if ([System.IO.Path]::IsPathRooted($InputPath)) {
    $InputPath
} else {
    Join-Path $projectRoot $InputPath
}
$resolvedOutput = if ([System.IO.Path]::IsPathRooted($OutputPath)) {
    $OutputPath
} else {
    Join-Path $projectRoot $OutputPath
}

if (-not (Test-Path -LiteralPath $resolvedInput)) {
    throw "Source image not found: $resolvedInput"
}
if ($OutputSize -lt 256) {
    throw "OutputSize must be at least 256 pixels."
}

$outputDirectory = Split-Path -Parent $resolvedOutput
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null

Add-Type -AssemblyName System.Drawing
if (-not ("NebulaAppIconExtractor" -as [type])) {
    Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class NebulaAppIconExtractor
{
    private static bool IsBackground(byte[] pixels, int index)
    {
        int offset = index * 4;
        int blue = pixels[offset];
        int green = pixels[offset + 1];
        int red = pixels[offset + 2];
        int minimum = Math.Min(red, Math.Min(green, blue));
        int maximum = Math.Max(red, Math.Max(green, blue));
        return minimum >= 238 && maximum - minimum <= 12;
    }

    private static void Enqueue(
        int index, int width, int height, bool[] background, int[] queue,
        ref int tail)
    {
        if (background[index])
        {
            return;
        }
        int x = index % width;
        int y = index / width;
        if ((x == 0 || x == width - 1 || y == 0 || y == height - 1)
            && !background[index])
        {
            background[index] = true;
            queue[tail++] = index;
        }
    }

    public static string Extract(string inputPath, string outputPath, int outputSize)
    {
        byte[] pixels;
        int width;
        int height;
        using (Bitmap input = new Bitmap(inputPath))
        {
            width = input.Width;
            height = input.Height;
            using (Bitmap source = new Bitmap(
                width, height, PixelFormat.Format32bppArgb))
            {
                using (Graphics graphics = Graphics.FromImage(source))
                {
                    graphics.DrawImageUnscaled(input, 0, 0);
                }
                Rectangle rectangle = new Rectangle(0, 0, width, height);
                BitmapData data = source.LockBits(
                    rectangle, ImageLockMode.ReadOnly,
                    PixelFormat.Format32bppArgb);
                pixels = new byte[width * height * 4];
                Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
                source.UnlockBits(data);
            }
        }

        int pixelCount = width * height;
        bool[] background = new bool[pixelCount];
        int[] queue = new int[pixelCount];
        int head = 0;
        int tail = 0;

        for (int x = 0; x < width; ++x)
        {
            Enqueue(x, width, height, background, queue, ref tail);
            Enqueue(
                (height - 1) * width + x,
                width, height, background, queue, ref tail);
        }
        for (int y = 1; y < height - 1; ++y)
        {
            Enqueue(y * width, width, height, background, queue, ref tail);
            Enqueue(
                y * width + width - 1,
                width, height, background, queue, ref tail);
        }

        while (head < tail)
        {
            int index = queue[head++];
            int x = index % width;
            int y = index / width;
            int[] neighbors = {
                index - 1, index + 1, index - width, index + width
            };
            for (int neighbor = 0; neighbor < neighbors.Length; ++neighbor)
            {
                int candidate = neighbors[neighbor];
                if (candidate < 0 || candidate >= pixelCount
                    || background[candidate]
                    || (neighbor == 0 && x == 0)
                    || (neighbor == 1 && x == width - 1))
                {
                    continue;
                }
                // Border pixels only become background when connected to the
                // exterior through white, so enclosed highlights stay intact.
                if (IsBackground(pixels, candidate))
                {
                    background[candidate] = true;
                    queue[tail++] = candidate;
                }
            }
        }

        bool[] visited = new bool[pixelCount];
        int[] componentQueue = new int[pixelCount];
        List<int> largest = new List<int>();
        for (int start = 0; start < pixelCount; ++start)
        {
            if (background[start] || visited[start])
            {
                continue;
            }
            int componentHead = 0;
            int componentTail = 0;
            componentQueue[componentTail++] = start;
            visited[start] = true;
            List<int> members = new List<int>();
            while (componentHead < componentTail)
            {
                int index = componentQueue[componentHead++];
                members.Add(index);
                int x = index % width;
                int y = index / width;
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        if (dx == 0 && dy == 0)
                        {
                            continue;
                        }
                        int nx = x + dx;
                        int ny = y + dy;
                        if (nx < 0 || nx >= width || ny < 0 || ny >= height)
                        {
                            continue;
                        }
                        int neighbor = ny * width + nx;
                        if (background[neighbor] || visited[neighbor])
                        {
                            continue;
                        }
                        visited[neighbor] = true;
                        componentQueue[componentTail++] = neighbor;
                    }
                }
            }
            if (members.Count > largest.Count)
            {
                largest = members;
            }
        }

        if (largest.Count == 0)
        {
            throw new InvalidOperationException(
                "No foreground icon was found in the source image.");
        }

        bool[] selected = new bool[pixelCount];
        int minX = width;
        int minY = height;
        int maxX = -1;
        int maxY = -1;
        foreach (int index in largest)
        {
            selected[index] = true;
            int x = index % width;
            int y = index / width;
            minX = Math.Min(minX, x);
            minY = Math.Min(minY, y);
            maxX = Math.Max(maxX, x);
            maxY = Math.Max(maxY, y);
        }

        // Distance from the edge lets boundary pixels borrow a clean interior
        // color before their white-background coverage becomes alpha.
        int[] depth = new int[pixelCount];
        head = 0;
        tail = 0;
        foreach (int index in largest)
        {
            int x = index % width;
            int y = index / width;
            bool atEdge =
                x == 0 || x == width - 1 || y == 0 || y == height - 1
                || !selected[index - 1] || !selected[index + 1]
                || !selected[index - width] || !selected[index + width];
            if (atEdge)
            {
                depth[index] = 1;
                queue[tail++] = index;
            }
        }
        while (head < tail)
        {
            int index = queue[head++];
            int x = index % width;
            int y = index / width;
            int[] neighbors = {
                index - 1, index + 1, index - width, index + width
            };
            for (int neighbor = 0; neighbor < neighbors.Length; ++neighbor)
            {
                int candidate = neighbors[neighbor];
                if (candidate < 0 || candidate >= pixelCount
                    || depth[candidate] != 0 || !selected[candidate]
                    || (neighbor == 0 && x == 0)
                    || (neighbor == 1 && x == width - 1))
                {
                    continue;
                }
                depth[candidate] = depth[index] + 1;
                queue[tail++] = candidate;
            }
        }

        int widthPixels = maxX - minX + 1;
        int heightPixels = maxY - minY + 1;
        int longest = Math.Max(widthPixels, heightPixels);
        int margin = (int)Math.Ceiling(longest * 0.055);
        int temporarySize = longest + margin * 2;
        int horizontalOffset = (temporarySize - widthPixels) / 2;
        int verticalOffset = (temporarySize - heightPixels) / 2;
        using (Bitmap temporary = new Bitmap(
            temporarySize, temporarySize, PixelFormat.Format32bppArgb))
        {
            Rectangle rectangle = new Rectangle(
                0, 0, temporarySize, temporarySize);
            BitmapData data = temporary.LockBits(
                rectangle, ImageLockMode.WriteOnly,
                PixelFormat.Format32bppArgb);
            byte[] outputPixels = new byte[
                temporarySize * temporarySize * 4];

            foreach (int index in largest)
            {
                int sourceX = index % width;
                int sourceY = index / width;
                int red = pixels[index * 4 + 2];
                int green = pixels[index * 4 + 1];
                int blue = pixels[index * 4];
                int alpha = 255;

                if (depth[index] <= 2)
                {
                    int best = -1;
                    int bestDepth = depth[index];
                    double bestDistance = Double.MaxValue;
                    for (int dy = -5; dy <= 5; ++dy)
                    {
                        for (int dx = -5; dx <= 5; ++dx)
                        {
                            int nx = sourceX + dx;
                            int ny = sourceY + dy;
                            if (nx < 0 || nx >= width
                                || ny < 0 || ny >= height)
                            {
                                continue;
                            }
                            int candidate = ny * width + nx;
                            if (!selected[candidate]
                                || depth[candidate] <= bestDepth)
                            {
                                continue;
                            }
                            double distance =
                                dx * dx + dy * dy;
                            if (depth[candidate] > bestDepth
                                || (depth[candidate] == bestDepth
                                    && distance < bestDistance))
                            {
                                // Prefer deeper pixels first, then the
                                // closest one among that deeper band.
                                if (best != -1
                                    && depth[best] > depth[candidate])
                                {
                                    continue;
                                }
                                best = candidate;
                                bestDepth = depth[candidate];
                                bestDistance = distance;
                            }
                        }
                    }
                    if (best >= 0)
                    {
                        double cleanRed = pixels[best * 4 + 2];
                        double cleanGreen = pixels[best * 4 + 1];
                        double cleanBlue = pixels[best * 4];
                        double vr = 255.0 - cleanRed;
                        double vg = 255.0 - cleanGreen;
                        double vb = 255.0 - cleanBlue;
                        double wr = 255.0 - red;
                        double wg = 255.0 - green;
                        double wb = 255.0 - blue;
                        double denominator =
                            vr * vr + vg * vg + vb * vb;
                        if (denominator > 900.0)
                        {
                            double coverage =
                                (wr * vr + wg * vg + wb * vb)
                                / denominator;
                            coverage = Math.Max(0.0, Math.Min(1.0, coverage));
                            alpha = (int)Math.Round(coverage * 255.0);
                            if (alpha < 8)
                            {
                                alpha = 0;
                            }
                            else if (alpha < 250)
                            {
                                // Remove white contamination from the
                                // anti-aliased rim instead of retaining a halo.
                                red = (int)Math.Round(cleanRed);
                                green = (int)Math.Round(cleanGreen);
                                blue = (int)Math.Round(cleanBlue);
                            }
                        }
                    }
                }

                if (alpha == 0)
                {
                    continue;
                }
                int destinationX = sourceX - minX + horizontalOffset;
                int destinationY = sourceY - minY + verticalOffset;
                int destination =
                    (destinationY * temporarySize + destinationX) * 4;
                outputPixels[destination] = (byte)blue;
                outputPixels[destination + 1] = (byte)green;
                outputPixels[destination + 2] = (byte)red;
                outputPixels[destination + 3] = (byte)alpha;
            }

            Marshal.Copy(
                outputPixels, 0, data.Scan0, outputPixels.Length);
            temporary.UnlockBits(data);

            using (Bitmap result = new Bitmap(
                outputSize, outputSize, PixelFormat.Format32bppArgb))
            {
                using (Graphics graphics = Graphics.FromImage(result))
                {
                    graphics.Clear(Color.Transparent);
                    graphics.CompositingMode =
                        CompositingMode.SourceCopy;
                    graphics.CompositingQuality =
                        CompositingQuality.HighQuality;
                    graphics.InterpolationMode =
                        InterpolationMode.HighQualityBicubic;
                    graphics.PixelOffsetMode =
                        PixelOffsetMode.HighQuality;
                    graphics.SmoothingMode =
                        SmoothingMode.HighQuality;
                    using (ImageAttributes attributes =
                        new ImageAttributes())
                    {
                        attributes.SetWrapMode(
                            WrapMode.TileFlipXY);
                        graphics.DrawImage(
                            temporary,
                            new Rectangle(
                                0, 0, outputSize, outputSize),
                            0, 0,
                            temporary.Width, temporary.Height,
                            GraphicsUnit.Pixel,
                            attributes);
                    }
                }
                result.Save(outputPath, ImageFormat.Png);
            }
        }

        return String.Format(
            "bbox=({0},{1})-({2},{3}); foreground={4}",
            minX, minY, maxX, maxY, largest.Count);
    }
}
"@
}

$summary = [NebulaAppIconExtractor]::Extract(
    $resolvedInput, $resolvedOutput, $OutputSize)
Write-Host "Transparent icon generated: $resolvedOutput"
Write-Host $summary
