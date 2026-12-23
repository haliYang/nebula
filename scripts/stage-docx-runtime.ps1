[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$PythonHome,
    [Parameter(Mandatory = $true)]
    [string]$Destination,
    [Parameter(Mandatory = $true)]
    [string]$Worker
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$pythonHomePath = (Resolve-Path -LiteralPath $PythonHome).Path
$python = Join-Path $pythonHomePath "python.exe"
$workerPath = (Resolve-Path -LiteralPath $Worker).Path
$requirements = Join-Path $projectRoot `
    "modules\nebula_docx_export\python\requirements.txt"
if (-not (Test-Path -LiteralPath $python -PathType Leaf)) {
    throw "Python runtime is missing python.exe: $pythonHomePath"
}

$version = & $python -c `
    "import sys; print(f'{sys.version_info.major}.{sys.version_info.minor};{sys.maxsize > 2147483647}')"
if ($LASTEXITCODE -ne 0) {
    throw "Cannot inspect Python runtime: $pythonHomePath"
}
if ($version.Trim() -ne "3.12;True") {
    throw "The DOCX worker requires 64-bit Python 3.12; found $version"
}

$destinationPath = [System.IO.Path]::GetFullPath($Destination)
$projectRootPath = [System.IO.Path]::GetFullPath($projectRoot)
$allowedRoots = @(
    (Join-Path $projectRootPath "dist"),
    (Join-Path $projectRootPath "build")
)
$insideAllowedRoot = $false
foreach ($allowedRoot in $allowedRoots) {
    if ($destinationPath.StartsWith(
            ($allowedRoot + [System.IO.Path]::DirectorySeparatorChar),
            [System.StringComparison]::OrdinalIgnoreCase)) {
        $insideAllowedRoot = $true
        break
    }
}
if (-not $insideAllowedRoot) {
    throw "Refusing to stage the DOCX runtime outside the project build or dist directories: $destinationPath"
}

if (Test-Path -LiteralPath $destinationPath) {
    Remove-Item -LiteralPath $destinationPath -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $destinationPath | Out-Null
Copy-Item -LiteralPath $workerPath -Destination $destinationPath -Force

$runtimePython = Join-Path $destinationPath "python"
New-Item -ItemType Directory -Force -Path $runtimePython | Out-Null
Copy-Item -Path (Join-Path $pythonHomePath "*") `
    -Destination $runtimePython -Recurse -Force

# Development headers, installers, tests and tooling are build-time inputs.
$removals = @(
    "include", "libs", "Scripts", "Doc", "Tools",
    "Lib\site-packages", "Lib\test", "Lib\idlelib", "Lib\tkinter",
    "Lib\ensurepip", "Lib\lib2to3", "Lib\unittest", "Lib\pydoc_data"
)
foreach ($relative in $removals) {
    $candidate = Join-Path $runtimePython $relative
    if (Test-Path -LiteralPath $candidate) {
        $resolvedCandidate = (Resolve-Path -LiteralPath $candidate).Path
        if (-not $resolvedCandidate.StartsWith(
                $runtimePython + [System.IO.Path]::DirectorySeparatorChar,
                [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to remove unexpected runtime path: $resolvedCandidate"
        }
        Remove-Item -LiteralPath $resolvedCandidate -Recurse -Force
    }
}

$sitePackages = Join-Path $runtimePython "Lib\site-packages"
New-Item -ItemType Directory -Force -Path $sitePackages | Out-Null
& $python -m pip install `
    --disable-pip-version-check `
    --only-binary=:all: `
    --no-compile `
    --target $sitePackages `
    -r $requirements
if ($LASTEXITCODE -ne 0) {
    throw "Installing pinned DOCX Python dependencies failed"
}

# Loader search happens before the worker can configure Python's home, so the
# interpreter DLLs must sit beside the executable as well as in python/.
foreach ($dll in Get-ChildItem -LiteralPath $pythonHomePath `
        -Filter "*.dll" -File) {
    Copy-Item -LiteralPath $dll.FullName `
        -Destination $destinationPath -Force
}

$appTarget = Join-Path $destinationPath "app"
New-Item -ItemType Directory -Force -Path $appTarget | Out-Null
Copy-Item -LiteralPath (Join-Path $projectRoot `
        "modules\nebula_docx_export\python\nebula_docx") `
    -Destination $appTarget -Recurse -Force

Write-Host "Staged embedded DOCX runtime at $destinationPath"
