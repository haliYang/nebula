param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$updater = Join-Path $projectRoot `
    "build\apps\nebula_updater\$Configuration\nebula_updater.exe"
if (-not (Test-Path -LiteralPath $updater -PathType Leaf)) {
    throw "Build nebula_updater first."
}
$qtCore = $null
foreach ($directory in ($env:PATH -split ';')) {
    if (-not $directory) {
        continue
    }
    foreach ($name in @("Qt5Core.dll", "Qt6Core.dll")) {
        $candidate = Join-Path $directory $name
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $qtCore = $candidate
            break
        }
    }
    if ($qtCore) {
        break
    }
}
if (-not $qtCore) {
    throw "Cannot find Qt5Core.dll or Qt6Core.dll on PATH."
}

$testRoot = Join-Path $projectRoot `
    "build\updater-smoke-$PID"
if (Test-Path -LiteralPath $testRoot) {
    Remove-Item -LiteralPath $testRoot -Recurse -Force
}
$installRoot = Join-Path $testRoot "install"
$packageRoot = Join-Path $testRoot "package"
$backupRoot = Join-Path $testRoot "backup"
$archive = Join-Path $testRoot `
    "Nebula-9.9.9-Windows-x64.zip"
$restartMarker = Join-Path $testRoot "restart-marker.txt"
$runtimeRoot = Join-Path $testRoot "staged-runtime"
New-Item -ItemType Directory -Force `
    -Path $installRoot, $packageRoot, $runtimeRoot | Out-Null
Copy-Item -LiteralPath $updater `
    -Destination (Join-Path $runtimeRoot "nebula_updater.exe") -Force
Copy-Item -LiteralPath $qtCore `
    -Destination (Join-Path $runtimeRoot (Split-Path -Leaf $qtCore)) -Force
$stagedUpdater = Join-Path $runtimeRoot "nebula_updater.exe"

function Write-TestFile([string]$Path, [string]$Content) {
    $parent = Split-Path -Parent $Path
    New-Item -ItemType Directory -Force -Path $parent | Out-Null
    [System.IO.File]::WriteAllText(
        $Path,
        $Content,
        (New-Object System.Text.UTF8Encoding($false))
    )
}

function New-Manifest(
    [string]$Root,
    [string]$Version,
    [string]$Path
) {
    $files = @(
        Get-ChildItem -LiteralPath $Root -Recurse -File |
            Where-Object { $_.FullName -ne $Path } |
            Sort-Object FullName |
            ForEach-Object {
                $relative = $_.FullName.Substring($Root.Length)
                $relative = $relative.TrimStart(
                    [char[]]@('\', '/')).Replace('\', '/')
                [ordered]@{
                    path = $relative
                    size = $_.Length
                    sha256 = (Get-FileHash -Algorithm SHA256 `
                        -LiteralPath $_.FullName).Hash.ToLowerInvariant()
                }
            }
    )
    $manifest = [ordered]@{
        schema = 1
        product = "nebula"
        version = $Version
        platform = "windows-x64"
        entrypoint = "nebula_markdown_editor.exe"
        files = $files
    }
    [System.IO.File]::WriteAllText(
        $Path,
        ($manifest | ConvertTo-Json -Depth 6),
        (New-Object System.Text.UTF8Encoding($false))
    )
}

Write-TestFile `
    (Join-Path $installRoot "nebula_markdown_editor.exe") `
    "old executable"
Write-TestFile (Join-Path $installRoot "app.qss") "old default theme"
Write-TestFile (Join-Path $installRoot "obsolete.txt") "old owned file"
$oldManifestPath = Join-Path $installRoot ".nebula-install.json"
New-Manifest $installRoot "1.5.0" $oldManifestPath
# Simulate a user-modified runtime stylesheet and an unmanaged note.
Write-TestFile (Join-Path $installRoot "app.qss") "custom user theme"
Write-TestFile (Join-Path $installRoot "notes.md") "user note"

Write-TestFile `
    (Join-Path $packageRoot "nebula_markdown_editor.exe") `
    "new executable"
Write-TestFile (Join-Path $packageRoot "app.qss") "new default theme"
Write-TestFile (Join-Path $packageRoot "added.txt") "new owned file"
$newManifestPath = Join-Path $packageRoot ".nebula-install.json"
New-Manifest $packageRoot "9.9.9" $newManifestPath

Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory(
    $packageRoot,
    $archive,
    [System.IO.Compression.CompressionLevel]::Optimal,
    $false
)
$archiveHash = (Get-FileHash -Algorithm SHA256 `
    -LiteralPath $archive).Hash.ToLowerInvariant()

$argumentList = @(
    "--wait-pid", "999999",
    "--archive", $archive,
    "--install-dir", $installRoot,
    "--restart-exe", $env:ComSpec,
    "--expected-version", "9.9.9",
    "--sha256", $archiveHash,
    "--backup-dir", $backupRoot,
    "--restart-arg", "/d",
    "--restart-arg", "/c",
    "--restart-arg", "echo restarted>$restartMarker",
    "--silent"
)
$argumentText = ($argumentList | ForEach-Object {
    if ($_ -match '[\s"]') {
        '"' + $_.Replace('"', '\"') + '"'
    } else {
        $_
    }
}) -join ' '
$processInfo = New-Object System.Diagnostics.ProcessStartInfo
$processInfo.FileName = $stagedUpdater
$processInfo.Arguments = $argumentText
$processInfo.UseShellExecute = $false
$processInfo.CreateNoWindow = $true
$processInfo.WorkingDirectory = $runtimeRoot
# Match the packaged application: the staged updater must not depend on a
# developer Qt installation being present on PATH.
$processInfo.EnvironmentVariables["PATH"] = `
    "$env:SystemRoot\System32;$env:SystemRoot"
$process = [System.Diagnostics.Process]::Start($processInfo)
if (-not $process.WaitForExit(120000)) {
    $process.Kill()
    throw "Updater smoke test timed out."
}
if ($process.ExitCode -ne 0) {
    throw "Updater exited with code $($process.ExitCode)."
}
$restartDeadline = [DateTime]::UtcNow.AddSeconds(10)
while (-not (Test-Path -LiteralPath $restartMarker -PathType Leaf) `
        -and [DateTime]::UtcNow -lt $restartDeadline) {
    Start-Sleep -Milliseconds 100
}
if (-not (Test-Path -LiteralPath $restartMarker -PathType Leaf)) {
    throw "Updater did not restart the application."
}
if ((Get-Content -LiteralPath $restartMarker -Raw).Trim() -ne "restarted") {
    throw "Restarted process did not complete its startup action."
}

$newExecutable = Get-Content `
    -LiteralPath (Join-Path $installRoot "nebula_markdown_editor.exe") -Raw
$customTheme = Get-Content `
    -LiteralPath (Join-Path $installRoot "app.qss") -Raw
if ($newExecutable -ne "new executable") {
    throw "The executable was not updated."
}
if ($customTheme -ne "custom user theme") {
    throw "Custom app.qss was overwritten."
}
if (-not (Test-Path -LiteralPath `
        (Join-Path $installRoot "added.txt"))) {
    throw "New managed file was not installed."
}
if (Test-Path -LiteralPath `
        (Join-Path $installRoot "obsolete.txt")) {
    throw "Obsolete managed file was not removed."
}
if (-not (Test-Path -LiteralPath `
        (Join-Path $installRoot "notes.md"))) {
    throw "Unmanaged user file was removed."
}
$installedManifest = Get-Content `
    -LiteralPath (Join-Path $installRoot ".nebula-install.json") -Raw |
    ConvertFrom-Json
if ($installedManifest.version -ne "9.9.9") {
    throw "Installed manifest version was not updated."
}

$legacyRoot = Join-Path $testRoot "legacy-package"
New-Item -ItemType Directory -Force -Path $legacyRoot | Out-Null
Write-TestFile `
    (Join-Path $legacyRoot "nebula_markdown_editor.exe") `
    "legacy executable"
Write-TestFile (Join-Path $legacyRoot "VERSION") "9.9.8"
Write-TestFile (Join-Path $legacyRoot "app.qss") "legacy default theme"
Write-TestFile (Join-Path $legacyRoot "legacy-only.txt") "legacy owned file"
$legacyArchive = Join-Path $testRoot `
    "Nebula-9.9.8-Windows-x64.zip"
[System.IO.Compression.ZipFile]::CreateFromDirectory(
    $legacyRoot,
    $legacyArchive,
    [System.IO.Compression.CompressionLevel]::Optimal,
    $false
)
$legacyHash = (Get-FileHash -Algorithm SHA256 `
    -LiteralPath $legacyArchive).Hash.ToLowerInvariant()
$legacyArguments = @(
    "--wait-pid", "999999",
    "--archive", $legacyArchive,
    "--install-dir", $installRoot,
    "--restart-exe", (Join-Path $installRoot "nebula_markdown_editor.exe"),
    "--expected-version", "9.9.8",
    "--sha256", $legacyHash,
    "--backup-dir", (Join-Path $testRoot "legacy-backup"),
    "--no-restart",
    "--silent"
)
$legacyArgumentText = ($legacyArguments | ForEach-Object {
    if ($_ -match '[\s"]') {
        '"' + $_.Replace('"', '\"') + '"'
    } else {
        $_
    }
}) -join ' '
$legacyInfo = New-Object System.Diagnostics.ProcessStartInfo
$legacyInfo.FileName = $stagedUpdater
$legacyInfo.Arguments = $legacyArgumentText
$legacyInfo.UseShellExecute = $false
$legacyInfo.CreateNoWindow = $true
$legacyInfo.WorkingDirectory = $runtimeRoot
$legacyInfo.EnvironmentVariables["PATH"] = `
    "$env:SystemRoot\System32;$env:SystemRoot"
$legacyProcess = [System.Diagnostics.Process]::Start($legacyInfo)
if (-not $legacyProcess.WaitForExit(120000)) {
    $legacyProcess.Kill()
    throw "Legacy rollback smoke test timed out."
}
if ($legacyProcess.ExitCode -ne 0) {
    throw "Legacy rollback updater exited with code $($legacyProcess.ExitCode)."
}
$legacyExecutable = Get-Content `
    -LiteralPath (Join-Path $installRoot "nebula_markdown_editor.exe") -Raw
$preservedTheme = Get-Content `
    -LiteralPath (Join-Path $installRoot "app.qss") -Raw
if ($legacyExecutable -ne "legacy executable") {
    throw "Legacy rollback did not replace the executable."
}
if ($preservedTheme -ne "custom user theme") {
    throw "Legacy rollback overwrote the custom app.qss."
}
if (-not (Test-Path -LiteralPath `
        (Join-Path $installRoot "legacy-only.txt"))) {
    throw "Legacy rollback did not install its managed file."
}
if (Test-Path -LiteralPath `
        (Join-Path $installRoot "added.txt")) {
    throw "Legacy rollback did not remove a newer managed file."
}
$legacyInstalledManifest = Get-Content `
    -LiteralPath (Join-Path $installRoot ".nebula-install.json") -Raw |
    ConvertFrom-Json
if ($legacyInstalledManifest.version -ne "9.9.8") {
    throw "Legacy rollback manifest version was not updated."
}

Write-Host "Updater smoke test passed: $testRoot"
