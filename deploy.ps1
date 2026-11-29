# ==============================================================================
# Deploy Kids Physics Game to pi@pi-event from Windows
# ==============================================================================
param(
    [string]$PiHost = "pi-event",
    [string]$PiUser = "pi"
)

$Target = "$PiUser@$PiHost"
$LocalDir = $PSScriptRoot

Write-Host "====================================================" -ForegroundColor Cyan
Write-Host " Deploying Kids Physics Lab to $Target" -ForegroundColor Green
Write-Host "====================================================" -ForegroundColor Cyan

# 1. Create target directory on Pi
Write-Host "`n[1/3] Preparing directory on $PiHost..." -ForegroundColor Yellow
ssh -4 -o ConnectTimeout=8 $Target "mkdir -p ~/kidscience"
if ($LASTEXITCODE -ne 0) {
    Write-Host "[!] Failed to connect to $Target. Please check hostname or password." -ForegroundColor Red
    exit 1
}

# 2. Transfer project files
Write-Host "`n[2/3] Transferring project files via SCP..." -ForegroundColor Yellow
scp -4 -r "$LocalDir\src" "$LocalDir\config" "$LocalDir\Makefile" "$LocalDir\setup_pi.sh" "$LocalDir\README.md" "$Target`:~/kidscience/"
if ($LASTEXITCODE -ne 0) {
    Write-Host "[!] SCP transfer failed." -ForegroundColor Red
    exit 1
}

# 3. Execute setup script on the Pi
Write-Host "`n[3/3] Running setup and compilation on the Pi..." -ForegroundColor Yellow
ssh -4 -t $Target "cd ~/kidscience && chmod +x setup_pi.sh && ./setup_pi.sh"

Write-Host "`n====================================================" -ForegroundColor Cyan
Write-Host " Deployment finished!" -ForegroundColor Green
Write-Host "====================================================" -ForegroundColor Cyan
