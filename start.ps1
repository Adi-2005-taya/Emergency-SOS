$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$backendExe = Join-Path $root "backend\build\sos_server.exe"
$dbPath = Join-Path $root "backend\emergency_sos.db"
$frontendDir = Join-Path $root "frontend"

if (-not (Test-Path $backendExe)) {
    Write-Host "Building C backend..."
    Push-Location (Join-Path $root "backend")
    mingw32-make all
    Pop-Location
}

Write-Host "Starting C Backend on http://localhost:8080 ..."
$backendProc = Start-Process -FilePath $backendExe -ArgumentList "--port", "8080", "--db", "`"$dbPath`"" -PassThru -NoNewWindow

try {
    Write-Host "Starting React Frontend on http://localhost:5173 ..."
    Push-Location $frontendDir
    npm run dev
} finally {
    Pop-Location -ErrorAction SilentlyContinue
    if ($backendProc -and -not $backendProc.HasExited) {
        Stop-Process -Id $backendProc.Id -Force
    }
}
