param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$application = Join-Path $projectRoot `
    "build\apps\markdown_editor\$Configuration\nebula_markdown_editor.exe"
$readme = Join-Path $projectRoot "apps\markdown_editor\README.md"
if (-not (Test-Path -LiteralPath $application -PathType Leaf)) {
    throw "Build nebula_markdown_editor first."
}

$testRoot = Join-Path $projectRoot `
    "build\update-ui-smoke-$PID"
New-Item -ItemType Directory -Force -Path $testRoot | Out-Null
$payloadPath = Join-Path $testRoot `
    "Nebula-9.9.9-Windows-x64.zip"
$payload = [System.Text.Encoding]::UTF8.GetBytes(
    "UI smoke test update payload")
[System.IO.File]::WriteAllBytes($payloadPath, $payload)
$digest = (Get-FileHash -Algorithm SHA256 `
    -LiteralPath $payloadPath).Hash.ToLowerInvariant()
$release = [ordered]@{
    tag_name = "v9.9.9"
    draft = $false
    prerelease = $false
    html_url = "https://github.com/haliYang/nebula/releases/tag/v9.9.9"
    assets = @(
        [ordered]@{
            name = "Nebula-9.9.9-Windows-x64.zip"
            browser_download_url = (
                [Uri]::new($payloadPath)).AbsoluteUri
            size = $payload.Length
            digest = "sha256:$digest"
        }
    )
}
$releasePath = Join-Path $testRoot "latest.json"
[System.IO.File]::WriteAllText(
    $releasePath,
    ($release | ConvertTo-Json -Depth 5),
    (New-Object System.Text.UTF8Encoding($false))
)
$screenshotPath = Join-Path $testRoot "update-available.png"

$processInfo = New-Object System.Diagnostics.ProcessStartInfo
$processInfo.FileName = $application
$processInfo.Arguments = (
    "`"$readme`" --screenshot `"$screenshotPath`" " +
    "--screenshot-delay 5500"
)
$processInfo.UseShellExecute = $false
$processInfo.CreateNoWindow = $true
$processInfo.WorkingDirectory = $projectRoot
$processInfo.EnvironmentVariables[
    "NEBULA_UPDATE_API_URL"] = [Uri]::new(
        $releasePath).AbsoluteUri
$processInfo.EnvironmentVariables[
    "NEBULA_UPDATE_DOWNLOAD_DIR"] = (
        Join-Path $testRoot "downloads")
$process = [System.Diagnostics.Process]::Start($processInfo)
if (-not $process.WaitForExit(30000)) {
    $process.Kill()
    throw "Update UI smoke test timed out."
}
if ($process.ExitCode -ne 0) {
    throw "Application exited with code $($process.ExitCode)."
}
if (-not (Test-Path -LiteralPath $screenshotPath -PathType Leaf)) {
    throw "Update UI screenshot was not created."
}

Write-Host "Update UI smoke screenshot: $screenshotPath"
