[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$SkillDirectory,
    [string]$OutputPath
)

$ErrorActionPreference = "Stop"
$source = (Resolve-Path -LiteralPath $SkillDirectory).Path
$manifest = Join-Path $source "manifest.json"
$instructions = Join-Path $source "SKILL.md"

if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) {
    throw "Skill directory has no manifest.json: $source"
}
if (-not (Test-Path -LiteralPath $instructions -PathType Leaf)) {
    throw "Skill directory has no SKILL.md: $source"
}
if (-not $OutputPath) {
    $name = Split-Path -Leaf $source
    $OutputPath = Join-Path (Split-Path -Parent $source) "$name.skill.json"
}
$outputFullPath = [System.IO.Path]::GetFullPath($OutputPath)
$sourcePrefix = $source.TrimEnd(
    [System.IO.Path]::DirectorySeparatorChar,
    [System.IO.Path]::AltDirectorySeparatorChar
) + [System.IO.Path]::DirectorySeparatorChar

$files = [ordered]@{}
$totalBytes = [int64]0
$fileCount = 0
Get-ChildItem -LiteralPath $source -Recurse -File -Force | ForEach-Object {
    if ($_.Attributes -band [System.IO.FileAttributes]::ReparsePoint) {
        throw "Skill packages cannot contain symbolic links: $($_.FullName)"
    }
    $fullPath = [System.IO.Path]::GetFullPath($_.FullName)
    if ($fullPath -eq $outputFullPath) {
        return
    }
    $relative = $fullPath.Substring($sourcePrefix.Length)
    $relative = $relative.Replace(
        [System.IO.Path]::DirectorySeparatorChar,
        [char]'/' )
    $totalBytes += $_.Length
    $fileCount++
    if ($fileCount -gt 500 -or $totalBytes -gt 10MB) {
        throw "Skill package exceeds 500 files or 10 MB."
    }
    $files[$relative] = [Convert]::ToBase64String(
        [System.IO.File]::ReadAllBytes($fullPath))
}

$bundle = [ordered]@{
    schemaVersion = 1
    files = $files
}
$json = $bundle | ConvertTo-Json -Depth 20 -Compress
$utf8 = New-Object System.Text.UTF8Encoding($false)
$outputDirectory = Split-Path -Parent $outputFullPath
if ($outputDirectory) {
    [System.IO.Directory]::CreateDirectory($outputDirectory) | Out-Null
}
[System.IO.File]::WriteAllText($outputFullPath, $json, $utf8)

$hash = (Get-FileHash -LiteralPath $outputFullPath -Algorithm SHA256).Hash.ToLowerInvariant()
$size = (Get-Item -LiteralPath $outputFullPath).Length
Write-Output "Bundle: $outputFullPath"
Write-Output "Size: $size"
Write-Output "SHA-256: $hash"
