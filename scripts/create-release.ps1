[CmdletBinding()]
param(
    [string]$Version = "",
    [string]$NotesFile = "",
    [string[]]$Assets = @(),
    [string]$TargetBranch = "main"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
if (-not $Version) {
    $Version = (Get-Content -LiteralPath `
        (Join-Path $projectRoot "VERSION") -Raw).Trim()
}
if (-not $NotesFile) {
    $NotesFile = Join-Path $projectRoot `
        "docs\RELEASE_NOTES_v$Version.md"
}
if (-not (Test-Path -LiteralPath $NotesFile -PathType Leaf)) {
    throw "Release notes not found: $NotesFile"
}
$expandedAssets = @()
foreach ($candidate in $Assets) {
    $expandedAssets += @($candidate -split ",")
}
$Assets = @($expandedAssets |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ })
if ($Assets.Count -eq 0) {
    throw "At least one release asset is required."
}
foreach ($asset in $Assets) {
    if (-not (Test-Path -LiteralPath $asset -PathType Leaf)) {
        throw "Release asset not found: $asset"
    }
}

$token = $env:GH_TOKEN
if (-not $token) {
    $token = $env:GITHUB_TOKEN
}
if (-not $token) {
    $credentialInput = @(
        "protocol=https",
        "host=github.com",
        "url=https://github.com",
        "",
        ""
    ) -join "`n"
    $credentialOutput = $credentialInput |
        git credential fill 2>$null
    if ($LASTEXITCODE -ne 0) {
        throw "GitHub credentials are unavailable. Set GH_TOKEN or sign in with Git Credential Manager."
    }
    $passwordLine = @($credentialOutput) |
        Where-Object { $_ -like "password=*" } |
        Select-Object -First 1
    if ($passwordLine) {
        $token = $passwordLine.Substring(
            "password=".Length)
    }
}
if (-not $token) {
    throw "GitHub authentication token is empty."
}

$repository = "haliYang/nebula"
$tagName = "v$Version"
$headers = @{
    Authorization = "Bearer $token"
    Accept = "application/vnd.github+json"
    "X-GitHub-Api-Version" = "2022-11-28"
    "User-Agent" = "Nebula-Release-Script"
}
$releaseNotes = [System.IO.File]::ReadAllText(
    (Resolve-Path -LiteralPath $NotesFile).Path)

$release = $null
try {
    $release = Invoke-RestMethod `
        -Uri "https://api.github.com/repos/$repository/releases/tags/$tagName" `
        -Headers $headers
    Write-Host "Using existing release $tagName."
} catch {
    $status = $null
    if ($_.Exception.Response) {
        $status = [int]$_.Exception.Response.StatusCode
    }
    if ($status -ne 404) {
        throw
    }
}

if (-not $release) {
    $releaseBody = [ordered]@{
        tag_name = $tagName
        target_commitish = $TargetBranch
        name = "Nebula $tagName"
        body = $releaseNotes
        draft = $false
        prerelease = $false
    } | ConvertTo-Json -Depth 4
    $release = Invoke-RestMethod `
        -Method Post `
        -Uri "https://api.github.com/repos/$repository/releases" `
        -Headers $headers `
        -ContentType "application/json" `
        -Body $releaseBody
    Write-Host "Created release $tagName."
} else {
    $releaseBody = [ordered]@{
        name = "Nebula $tagName"
        body = $releaseNotes
        draft = $false
        prerelease = $false
    } | ConvertTo-Json -Depth 4
    $release = Invoke-RestMethod `
        -Method Patch `
        -Uri "https://api.github.com/repos/$repository/releases/$($release.id)" `
        -Headers $headers `
        -ContentType "application/json" `
        -Body $releaseBody
    Write-Host "Updated existing release $tagName."
}

foreach ($asset in $Assets) {
    $assetPath = (Resolve-Path -LiteralPath $asset).Path
    $assetName = Split-Path -Leaf $assetPath
    $existing = @($release.assets) |
        Where-Object { $_.name -eq $assetName } |
        Select-Object -First 1
    if ($existing) {
        Write-Host "Replacing existing asset $assetName."
        Invoke-RestMethod `
            -Method Delete `
            -Uri "https://api.github.com/repos/$repository/releases/assets/$($existing.id)" `
            -Headers $headers | Out-Null
    }

    $encodedName = [Uri]::EscapeDataString($assetName)
    $uploadUri = "https://uploads.github.com/repos/$repository/releases/$($release.id)/assets?name=$encodedName"
    Write-Host "Uploading $assetName..."
    $response = Invoke-WebRequest `
        -Method Post `
        -Uri $uploadUri `
        -Headers $headers `
        -ContentType "application/octet-stream" `
        -InFile $assetPath `
        -TimeoutSec 1800 `
        -UseBasicParsing
    if ($response.StatusCode -lt 200 -or $response.StatusCode -ge 300) {
        throw "Upload failed for $assetName with HTTP $($response.StatusCode)."
    }
    Write-Host "Uploaded $assetName."
}

$release = Invoke-RestMethod `
    -Uri "https://api.github.com/repos/$repository/releases/tags/$tagName" `
    -Headers $headers
Write-Host "GitHub Release: $($release.html_url)"
foreach ($asset in $release.assets) {
    Write-Host ("Asset: {0} ({1} bytes)" -f `
        $asset.name, $asset.size)
}
