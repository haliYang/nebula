param(
    [Parameter(Mandatory = $true)]
    [string]$ExtensionDirectory,

    [Parameter(Mandatory = $true)]
    [string]$OutputPath
)

$ErrorActionPreference = "Stop"

$source = (Resolve-Path -LiteralPath $ExtensionDirectory).Path
$items = @(Get-ChildItem -LiteralPath $source -Recurse -Force)
$links = @($items | Where-Object {
    $_.Attributes -band [System.IO.FileAttributes]::ReparsePoint
})
if ($links.Count -gt 0) {
    throw "Extension packages cannot contain symbolic links or junctions."
}

$files = [ordered]@{}
$fileItems = @($items | Where-Object { -not $_.PSIsContainer })
if ($fileItems.Count -eq 0 -or $fileItems.Count -gt 500) {
    throw "An extension package must contain between 1 and 500 files."
}

$totalBytes = 0
foreach ($item in $fileItems) {
    $relative = [System.IO.Path]::GetRelativePath($source, $item.FullName)
    $relative = $relative.Replace('\', '/')
    $bytes = [System.IO.File]::ReadAllBytes($item.FullName)
    $totalBytes += $bytes.Length
    $files[$relative] = [Convert]::ToBase64String($bytes)
}
if ($totalBytes -gt 64MB) {
    throw "The decoded extension package exceeds 64 MB."
}

$root = [ordered]@{
    schemaVersion = 1
    files = $files
}
$json = $root | ConvertTo-Json -Depth 8 -Compress
$output = [System.IO.Path]::GetFullPath($OutputPath)
$parent = [System.IO.Path]::GetDirectoryName($output)
[System.IO.Directory]::CreateDirectory($parent) | Out-Null
[System.IO.File]::WriteAllText(
    $output,
    $json,
    [System.Text.UTF8Encoding]::new($false))

$bytes = [System.IO.File]::ReadAllBytes($output)
$sha256Provider = [System.Security.Cryptography.SHA256]::Create()
try {
    $hash = $sha256Provider.ComputeHash($bytes)
}
finally {
    $sha256Provider.Dispose()
}
$sha256 = [Convert]::ToHexString($hash).ToLowerInvariant()

Write-Output "Output: $output"
Write-Output "Size: $($bytes.Length)"
Write-Output "SHA-256: $sha256"
