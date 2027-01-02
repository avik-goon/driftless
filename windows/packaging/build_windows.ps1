# Builds Driftless Windows binaries (driftless-pc.exe + driftless-win.exe) and packages a portable zip.
param(
    [string]$Configuration = "Release",
    [switch]$SkipShell
)

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$WinDir = Split-Path -Parent $ScriptDir
$BuildDir = Join-Path $WinDir "build"
$DistDir = Join-Path $WinDir "dist"
$StageDir = Join-Path $DistDir "driftless-win-x64"
$ZipPath = Join-Path $DistDir "driftless-win-x64.zip"

$BuildShellFlag = if ($SkipShell) { "OFF" } else { "ON" }

cmake -S $WinDir -B $BuildDir -A x64 "-DDRIFTLESS_BUILD_SHELL=$BuildShellFlag"
cmake --build $BuildDir --config $Configuration --parallel

if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

$OutBin = Join-Path $BuildDir $Configuration
if (-not (Test-Path (Join-Path $OutBin "driftless-pc.exe"))) {
    $OutBin = $BuildDir
}

Copy-Item (Join-Path $OutBin "driftless-pc.exe") $StageDir -Force
if (Test-Path (Join-Path $OutBin "driftless-win.exe")) {
    Copy-Item (Join-Path $OutBin "driftless-win.exe") $StageDir -Force
}
Copy-Item (Join-Path $WinDir "ui") (Join-Path $StageDir "ui") -Recurse -Force
Copy-Item (Join-Path $WinDir "README.md") (Join-Path $StageDir "README.md") -Force
if (Test-Path (Join-Path $ScriptDir "driftless.ico")) {
    Copy-Item (Join-Path $ScriptDir "driftless.ico") $StageDir -Force
}

Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -Force
Write-Host "Built Windows portable package: $ZipPath"

# Optional Inno Setup single-file installer (.exe)
$IssFile = Join-Path $ScriptDir "installer.iss"
$Iscc = Get-Command iscc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue
if (-not $Iscc) {
    $Candidates = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles}\Inno Setup 6\ISCC.exe",
        "${env:LOCALAPPDATA}\Programs\Inno Setup 6\ISCC.exe"
    )
    foreach ($c in $Candidates) {
        if (Test-Path $c) { $Iscc = $c; break }
    }
}
if ($Iscc -and (Test-Path $IssFile)) {
    & $Iscc $IssFile
    if ($LASTEXITCODE -ne 0) {
        throw "Inno Setup compiler failed with exit code $LASTEXITCODE"
    }
    Write-Host "Built Windows installer EXE in: $DistDir"
} else {
    Write-Host "Inno Setup (ISCC.exe) not found; skipping installer .exe generation."
}
