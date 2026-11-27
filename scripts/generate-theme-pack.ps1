param(
    [string]$SourceDir = "modules/nebula_theme_widget/themes",
    [string]$Destination = "plugins/themes/nebula-core-pack"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $projectRoot $SourceDir
$destination = Join-Path $projectRoot $Destination

New-Item -ItemType Directory -Force -Path $destination | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $destination "backgrounds") | Out-Null

Copy-Item -LiteralPath (Join-Path $source "nebula-themes.json") -Destination $destination -Force
Copy-Item -LiteralPath (Join-Path $source "nebula-vivid-themes.json") -Destination $destination -Force
Copy-Item -LiteralPath (Join-Path $source "theme.json") -Destination (Join-Path $destination "qdts-light.json") -Force
Copy-Item -Path (Join-Path $source "backgrounds\*.svg") `
    -Destination (Join-Path $destination "backgrounds") -Force

$manifest = Get-Content -Raw -Encoding UTF8 (Join-Path $source "manifest.json") |
    ConvertFrom-Json

$themes = foreach ($theme in $manifest.themes) {
    $file = [string]$theme.file
    if ($file -eq ":/themes/nebula-themes.json") {
        $file = "nebula-themes.json"
    } elseif ($file -eq ":/themes/nebula-vivid-themes.json") {
        $file = "nebula-vivid-themes.json"
    } elseif ($file -eq ":/themes/qdts-light.json") {
        $file = "qdts-light.json"
    }

    $item = [ordered]@{
        id = $theme.id
        name = $theme.name
        description = $theme.description
        file = $file
        mode = $theme.mode
    }
    if ($theme.PSObject.Properties.Name -contains "backgroundImage") {
        $item.backgroundImage = ([string]$theme.backgroundImage).Replace(
            ":/themes/backgrounds/", "backgrounds/")
        $item.backgroundImageFit = $theme.backgroundImageFit
        $item.backgroundImageOpacity = $theme.backgroundImageOpacity
        $item.panelOpacity = $theme.panelOpacity
    }
    [pscustomobject]$item
}

$pack = [ordered]@{
    themePackVersion = 1
    id = "nebula-core-pack"
    name = "Nebula Core Theme Pack"
    version = "1.0.0"
    themes = @($themes)
}

$packJson = $pack | ConvertTo-Json -Depth 20
Set-Content -LiteralPath (Join-Path $destination "theme-pack.json") `
    -Value $packJson -Encoding UTF8

