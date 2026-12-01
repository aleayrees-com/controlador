$ErrorActionPreference = 'Stop'
$venv = Join-Path $PSScriptRoot '.venv'
if (-not (Test-Path -LiteralPath $venv)) {
  python -m venv $venv
}
$python = Join-Path $venv 'Scripts\python.exe'
& $python -m pip install 'pyinstaller==6.20.0' 'qrcode==8.2'
if ($LASTEXITCODE -ne 0) { throw "PyInstaller falhou: $LASTEXITCODE" }
Push-Location $PSScriptRoot
try {
  & $python -m PyInstaller --noconfirm --clean --onefile --windowed --name 'Pads Worship Remote' --add-data 'phone.html;.' --add-data 'phone.css;.' --add-data 'phone.js;.' app.py
  if ($LASTEXITCODE -ne 0) { throw "Empacotamento falhou: $LASTEXITCODE" }
} finally {
  Pop-Location
}
