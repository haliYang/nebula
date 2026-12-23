[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [string]$QtBin = $env:QT_BIN,
    [string]$PythonHome = $env:NEBULA_DOCX_PYTHON_HOME
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$version = (Get-Content -LiteralPath `
    (Join-Path $projectRoot "VERSION") -Raw).Trim()
$releaseNotes = Join-Path $projectRoot `
    "docs\RELEASE_NOTES_v$version.md"
$buildExe = Join-Path $projectRoot "build\apps\nebula-widget\$Configuration\nebula.exe"
$buildQmlExe = Join-Path $projectRoot "build\apps\nebula-qml\$Configuration\nebula-qml.exe"
$buildMarkdownEditorExe = Join-Path $projectRoot `
    "build\apps\markdown_editor\$Configuration\nebula_markdown_editor.exe"
$buildUpdaterExe = Join-Path $projectRoot `
    "build\apps\nebula_updater\$Configuration\nebula_updater.exe"
$buildDocxWorkerExe = Join-Path $projectRoot `
    "build\modules\nebula_docx_export\$Configuration\nebula_docx_worker.exe"

if (-not (Test-Path -LiteralPath $buildExe -PathType Leaf)) {
    throw "Cannot find $buildExe. Build the $Configuration configuration first."
}
if (-not (Test-Path -LiteralPath $buildQmlExe -PathType Leaf)) {
    throw "Cannot find $buildQmlExe. Build the $Configuration configuration first."
}
if (-not (Test-Path -LiteralPath $buildMarkdownEditorExe -PathType Leaf)) {
    throw "Cannot find $buildMarkdownEditorExe. Build the $Configuration configuration first."
}
if (-not (Test-Path -LiteralPath $buildUpdaterExe -PathType Leaf)) {
    throw "Cannot find $buildUpdaterExe. Build the $Configuration configuration first."
}
if (-not (Test-Path -LiteralPath $releaseNotes -PathType Leaf)) {
    throw "Cannot find release notes for version $version at $releaseNotes."
}

if (-not $QtBin) {
    $qmake = Get-Command qmake -ErrorAction SilentlyContinue
    if (-not $qmake) {
        throw "Pass -QtBin with the Qt bin directory, or set QT_BIN."
    }
    $QtBin = Split-Path -Parent $qmake.Source
}
$QtBin = (Resolve-Path -LiteralPath $QtBin).Path
# windeployqt resolves the active Qt installation through qmake on PATH.
# Keep the explicitly selected kit ahead of any machine-wide Qt installation.
$env:PATH = "$QtBin;$env:PATH"

$windeployqt = Join-Path $QtBin "windeployqt.exe"
if (-not (Test-Path -LiteralPath $windeployqt -PathType Leaf)) {
    throw "Cannot find windeployqt at $windeployqt"
}

$dist = Join-Path $projectRoot "dist\nebula-$Configuration"
if (Test-Path -LiteralPath $dist -PathType Container) {
    $resolvedDist = (Resolve-Path -LiteralPath $dist).Path
    $distRoot = [System.IO.Path]::GetFullPath(
        (Join-Path $projectRoot "dist"))
    if (-not $resolvedDist.StartsWith(
            $distRoot + [System.IO.Path]::DirectorySeparatorChar,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to clear an unexpected package directory: $resolvedDist"
    }
    Remove-Item -LiteralPath $resolvedDist -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $dist | Out-Null
Copy-Item -LiteralPath $buildExe -Destination $dist -Force
Copy-Item -LiteralPath $buildQmlExe -Destination $dist -Force
Copy-Item -LiteralPath $buildMarkdownEditorExe -Destination $dist -Force
Copy-Item -LiteralPath $buildUpdaterExe -Destination $dist -Force
if (-not $PythonHome) {
    $localPython = Join-Path $projectRoot ".tools\python312"
    if (Test-Path -LiteralPath $localPython -PathType Container) {
        $PythonHome = $localPython
    }
}
if (-not $PythonHome) {
    throw "Pass -PythonHome or set NEBULA_DOCX_PYTHON_HOME to a full 64-bit Python 3.12 installation."
}
& (Join-Path $PSScriptRoot "stage-docx-runtime.ps1") `
    -PythonHome $PythonHome `
    -Destination (Join-Path $dist "docx-runtime") `
    -Worker $buildDocxWorkerExe
$markdownRuntimeDir = Split-Path -Parent $buildMarkdownEditorExe
New-Item -ItemType Directory -Force `
    -Path (Join-Path $dist "translations") | Out-Null
$markdownTranslations = @(Get-ChildItem -LiteralPath `
    (Join-Path $markdownRuntimeDir "translations") -Filter "*.qm" -File)
if ($markdownTranslations.Count -eq 0) {
    throw "Cannot find Markdown editor translation resources in $markdownRuntimeDir."
}
foreach ($translation in $markdownTranslations) {
    Copy-Item -LiteralPath $translation.FullName `
        -Destination (Join-Path $dist "translations") -Force
}
$tlsDlls = @()
foreach ($pattern in @("libssl-*.dll", "libcrypto-*.dll")) {
    $matches = @(Get-ChildItem -LiteralPath $markdownRuntimeDir `
        -Filter $pattern -File)
    if ($matches.Count -eq 0) {
        throw "Cannot find OpenSSL runtime $pattern in $markdownRuntimeDir."
    }
    $tlsDlls += $matches
}
foreach ($tlsDll in $tlsDlls) {
    Copy-Item -LiteralPath $tlsDll.FullName `
        -Destination $dist -Force
}
Copy-Item -LiteralPath (Join-Path $projectRoot "README.md") -Destination $dist -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "VERSION") -Destination $dist -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "CHANGELOG.md") -Destination $dist -Force
Copy-Item -LiteralPath $releaseNotes `
    -Destination (Join-Path $dist "RELEASE_NOTES.md") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "THIRD_PARTY_NOTICES.md") `
    -Destination $dist -Force
# Keep an editable runtime copy beside the executable. The application falls
# back to its embedded template if this file is removed or invalid.
Copy-Item -LiteralPath (Join-Path $projectRoot "modules\nebula_theme_widget\resources\app.qss") `
    -Destination (Join-Path $dist "app.qss") -Force

# Publish the UI-independent modules as a separate CMake SDK. Consumers can
# install only this component and never pull in Widgets, Quick or WebEngine.
$sdkDist = Join-Path $projectRoot "dist\nebula-sdk"
$cmake = Get-Command cmake -ErrorAction Stop
& $cmake.Source --install (Join-Path $projectRoot "build") `
    --config $Configuration `
    --component NebulaSDK `
    --prefix $sdkDist
if ($LASTEXITCODE -ne 0) {
    throw "NebulaSDK install failed with exit code $LASTEXITCODE"
}

# Provider plugins are optional runtime artifacts. Install only the plugin
# component into the application directory so QPluginLoader can discover them.
& $cmake.Source --install (Join-Path $projectRoot "build") `
    --config $Configuration `
    --component NebulaPlugins `
    --prefix $dist
if ($LASTEXITCODE -ne 0) {
    throw "NebulaPlugins install failed with exit code $LASTEXITCODE"
}

$licenseDir = Join-Path $dist "licenses"
New-Item -ItemType Directory -Force -Path $licenseDir | Out-Null
Copy-Item -LiteralPath (Join-Path $projectRoot "modules\nebula_markdown_core\vendor\md4c\LICENSE.md") `
    -Destination (Join-Path $licenseDir "md4c-LICENSE.md") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "third_party\highlight\LICENSE") `
    -Destination (Join-Path $licenseDir "highlight.js-LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "third_party\katex\LICENSE") `
    -Destination (Join-Path $licenseDir "KaTeX-LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "third_party\codemirror\NOTICE") `
    -Destination (Join-Path $licenseDir "CodeMirror-NOTICE.txt") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "third_party\mermaid\LICENSE") `
    -Destination (Join-Path $licenseDir "Mermaid-LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "third_party\echarts\LICENSE") `
    -Destination (Join-Path $licenseDir "ECharts-LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $projectRoot "modules\nebula_docx_export\worker\third_party\pybind11\LICENSE") `
    -Destination (Join-Path $licenseDir "pybind11-LICENSE.txt") -Force
Copy-Item -LiteralPath (Join-Path $PythonHome "LICENSE.txt") `
    -Destination (Join-Path $licenseDir "Python-LICENSE.txt") -Force

# Qt WebEngine and the other Qt modules are distributed under Qt's own
# licensing terms. Copy the license texts supplied by the selected Qt kit.
$qtRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $QtBin))
$qtLicenseSource = Join-Path $qtRoot "Licenses"
if (Test-Path -LiteralPath $qtLicenseSource -PathType Container) {
    $qtLicenseTarget = Join-Path $licenseDir "qt"
    New-Item -ItemType Directory -Force -Path $qtLicenseTarget | Out-Null
    Copy-Item -Path (Join-Path $qtLicenseSource "*") `
        -Destination $qtLicenseTarget -Force
}

if (-not $env:VCINSTALLDIR) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $vsInstall = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath
        if ($vsInstall) {
            $env:VCINSTALLDIR = Join-Path $vsInstall.Trim() "VC"
        }
    }
}

$deployTargets = @(
    @{ Name = "nebula.exe"; QmlDir = $null },
    @{
        Name = "nebula-qml.exe"
        QmlDir = Join-Path $projectRoot "apps\nebula-qml\qml"
    },
    @{
        Name = "nebula_markdown_editor.exe"
        QmlDir = Join-Path $projectRoot "apps\markdown_editor\qml"
    }
)
foreach ($target in $deployTargets) {
    $deployArgs = @("--dir", $dist, "--compiler-runtime")
    if ($Configuration -eq "Debug") {
        $deployArgs += "--debug"
    } else {
        $deployArgs += @("--release", "--no-translations")
    }
    if ($target.QmlDir) {
        $deployArgs += @("--qmldir", $target.QmlDir)
    }
    $deployArgs += (Join-Path $dist $target.Name)

    & $windeployqt @deployArgs
    if ($LASTEXITCODE -ne 0) {
        throw "windeployqt failed for $($target.Name) with exit code $LASTEXITCODE"
    }
}

# WebEngine is loaded through the optional Markdown plugin rather than linked
# directly by either application. Point windeployqt at that DLL so it also
# deploys Qt WebEngine Core, its helper process and runtime resources.
$webEnginePlugin = Join-Path $dist `
    "plugins\renderers\markdown\webengine\nebula_markdown_webengine_plugin.dll"
if (Test-Path -LiteralPath $webEnginePlugin -PathType Leaf) {
    & $windeployqt --dir $dist --release --no-translations `
        --webenginewidgets $webEnginePlugin
    if ($LASTEXITCODE -ne 0) {
        throw "windeployqt failed for the WebEngine plugin with exit code $LASTEXITCODE"
    }
}

$manifestPath = Join-Path $dist ".nebula-install.json"
$manifestFiles = @(
    Get-ChildItem -LiteralPath $dist -Recurse -File |
        Where-Object { $_.FullName -ne $manifestPath } |
        Sort-Object FullName |
        ForEach-Object {
            $relativePath = $_.FullName.Substring($dist.Length)
            $relativePath = $relativePath.TrimStart(
                [char[]]@('\', '/')).Replace('\', '/')
            [ordered]@{
                path = $relativePath
                size = $_.Length
                sha256 = (Get-FileHash -Algorithm SHA256 `
                    -LiteralPath $_.FullName).Hash.ToLowerInvariant()
            }
        }
)
$manifest = [ordered]@{
    schema = 1
    product = "nebula"
    version = $version
    platform = "windows-x64"
    entrypoint = "nebula_markdown_editor.exe"
    files = $manifestFiles
}
$manifestJson = $manifest | ConvertTo-Json -Depth 6
[System.IO.File]::WriteAllText(
    $manifestPath,
    $manifestJson,
    (New-Object System.Text.UTF8Encoding($false))
)

$archivePath = Join-Path `
    (Split-Path -Parent $dist) `
    "Nebula-$version-Windows-x64.zip"
if (Test-Path -LiteralPath $archivePath -PathType Leaf) {
    Remove-Item -LiteralPath $archivePath -Force
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory(
    $dist,
    $archivePath,
    [System.IO.Compression.CompressionLevel]::Optimal,
    $false
)

$sdkArchivePath = Join-Path `
    (Split-Path -Parent $dist) `
    "Nebula-SDK-$version-Windows-x64.zip"
if (Test-Path -LiteralPath $sdkArchivePath -PathType Leaf) {
    Remove-Item -LiteralPath $sdkArchivePath -Force
}
[System.IO.Compression.ZipFile]::CreateFromDirectory(
    $sdkDist,
    $sdkArchivePath,
    [System.IO.Compression.CompressionLevel]::Optimal,
    $false
)

Write-Host "Application package created: $dist"
Write-Host "Release archive created: $archivePath"
Write-Host "SDK release archive created: $sdkArchivePath"
Write-Host "Reusable module SDK created: $sdkDist"

