param(
  [string]$ExecutablePath = (Join-Path $PSScriptRoot 'build\publish\PadsWorshipPlayer.exe'),
  [string]$LibraryPath = (Join-Path $PSScriptRoot 'Pads'),
  [string]$Destination = (Join-Path $PSScriptRoot 'dist\Pads Worship Player Portable'),
  [switch]$SkipArchive,
  [switch]$ReplaceExisting
)

$ErrorActionPreference = 'Stop'
$executable = Resolve-Path -LiteralPath $ExecutablePath -ErrorAction Stop
$library = Resolve-Path -LiteralPath $LibraryPath -ErrorAction Stop
$destinationParent = Split-Path -Parent $Destination
$destinationName = Split-Path -Leaf $Destination
$resolvedParent = [System.IO.Path]::GetFullPath($destinationParent)
$resolvedDestination = Join-Path $resolvedParent $destinationName
$archivePath = "$resolvedDestination.zip"
$distRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'dist'))
$allowedPrefix = $distRoot.TrimEnd('\') + '\'
$insideDist = $resolvedDestination.StartsWith($allowedPrefix, [System.StringComparison]::OrdinalIgnoreCase)

if (-not $insideDist) {
  throw "O pacote precisa ficar dentro da pasta dist do projeto: $resolvedDestination"
}

if ((Test-Path -LiteralPath $resolvedDestination) -or
    ((-not $SkipArchive) -and (Test-Path -LiteralPath $archivePath))) {
  if (-not $ReplaceExisting) {
    throw "O destino já existe; use -ReplaceExisting para recriar apenas o pacote do projeto: $resolvedDestination"
  }
  if (Test-Path -LiteralPath $resolvedDestination) {
    Remove-Item -LiteralPath $resolvedDestination -Recurse -Force
  }
  if ((-not $SkipArchive) -and (Test-Path -LiteralPath $archivePath)) {
    Remove-Item -LiteralPath $archivePath -Force
  }
}

New-Item -ItemType Directory -Path $resolvedDestination -Force | Out-Null
Copy-Item -LiteralPath $executable.Path -Destination $resolvedDestination
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'REAPER-ROTAS.txt') -Destination $resolvedDestination
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination (Join-Path $resolvedDestination 'LEIA-ME.txt')
$padsDestination = Join-Path $resolvedDestination 'Pads'
$copyResult = & robocopy.exe $library.Path $padsDestination /E /COPY:DAT /DCOPY:DAT /R:2 /W:2 /MT:8
if ($LASTEXITCODE -ge 8) {
  throw "Falha ao copiar a biblioteca de pads (robocopy $LASTEXITCODE)."
}

Write-Output "Aplicativo portátil pronto em: $resolvedDestination"
Write-Output "Inclui $((Get-ChildItem -LiteralPath $padsDestination -Recurse -File -Filter '*.mp3').Count) pads MP3."
if (-not $SkipArchive) {
  Compress-Archive -Path (Join-Path $resolvedDestination '*') `
    -DestinationPath $archivePath -CompressionLevel Fastest
  Write-Output "Arquivo para compartilhar: $archivePath"
}
