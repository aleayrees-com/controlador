param(
  [string]$LibraryPath = (Join-Path $PSScriptRoot '..\PadsWorshipPlayer\Pads'),
  [switch]$ReplaceExisting
)

$ErrorActionPreference = 'Stop'
$bundle = Join-Path $PSScriptRoot 'build\release\PadsWorshipVST3_artefacts\Release\VST3\Pads Worship.vst3'
$dist = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'dist'))
$target = [System.IO.Path]::GetFullPath((Join-Path $dist 'Pads Worship.vst3'))
$archive = Join-Path $dist 'Pads Worship VST3.zip'
$source = Resolve-Path -LiteralPath $bundle -ErrorAction Stop
$library = Resolve-Path -LiteralPath $LibraryPath -ErrorAction Stop

if (-not $target.StartsWith($dist.TrimEnd('\') + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
  throw "Destino invalido: $target; esperado dentro de $dist"
}
New-Item -ItemType Directory -Path $dist -Force | Out-Null
if ((Test-Path -LiteralPath $target) -or (Test-Path -LiteralPath $archive)) {
  if (-not $ReplaceExisting) {
    throw "Pacote existente em $dist; use -ReplaceExisting para recriar."
  }
  if (Test-Path -LiteralPath $target) {
    Remove-Item -LiteralPath $target -Recurse -Force
  }
  if (Test-Path -LiteralPath $archive) {
    Remove-Item -LiteralPath $archive -Force
  }
}

Copy-Item -LiteralPath $source.Path -Destination $target -Recurse
$resourcePads = Join-Path $target 'Contents\Resources\Pads'
New-Item -ItemType Directory -Path $resourcePads -Force | Out-Null
& robocopy.exe $library.Path $resourcePads /E /COPY:DAT /DCOPY:DAT /R:2 /W:2 /MT:8 | Out-Null
if ($LASTEXITCODE -ge 8) {
  throw "Falha ao copiar os MP3s: robocopy $LASTEXITCODE"
}
$readme = Join-Path $dist 'LEIA-ME.txt'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination $readme
Compress-Archive -LiteralPath $target, $readme -DestinationPath $archive -CompressionLevel Fastest
$count = (Get-ChildItem -LiteralPath $resourcePads -Recurse -File -Filter '*.mp3').Count
Write-Output "VST3: $target"
Write-Output "ZIP: $archive"
Write-Output "MP3s: $count"
