param(
  [string]$LibraryPath = (Join-Path $PSScriptRoot '..\PadsWorshipPlayer\Pads'),
  [switch]$ReplaceExisting
)

$ErrorActionPreference = 'Stop'
$bundle = Join-Path $PSScriptRoot 'build\release\PadsWorshipVST3_artefacts\Release\VST3\Pads Worship.vst3'
$dist = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'dist'))
$target = [System.IO.Path]::GetFullPath((Join-Path $dist 'Pads Worship.vst3'))
$archive = Join-Path $dist 'Pads Worship VST3.zip'
$remote = Join-Path $PSScriptRoot '..\PadsWorshipRemote\dist\Pads Worship Remote.exe'
$source = Resolve-Path -LiteralPath $bundle -ErrorAction Stop
$library = Resolve-Path -LiteralPath $LibraryPath -ErrorAction Stop
$soundTouch = Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'build\release\_deps\soundtouch-src') -ErrorAction Stop
$remoteFile = Resolve-Path -LiteralPath $remote -ErrorAction Stop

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
$soundTouchDll = Join-Path $target 'Contents\x86_64-win\SoundTouchDLL.dll'
if (-not (Test-Path -LiteralPath $soundTouchDll)) {
  throw "Biblioteca de tempo ausente: $soundTouchDll; esperado SoundTouchDLL.dll"
}
$thirdParty = Join-Path $target 'Contents\Resources\ThirdParty'
New-Item -ItemType Directory -Path $thirdParty -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $soundTouch.Path 'COPYING.TXT') -Destination (Join-Path $thirdParty 'SoundTouch-LICENSE.txt')
Compress-Archive -LiteralPath @(
  (Join-Path $soundTouch.Path 'include'),
  (Join-Path $soundTouch.Path 'source'),
  (Join-Path $soundTouch.Path 'CMakeLists.txt'),
  (Join-Path $soundTouch.Path 'COPYING.TXT'),
  (Join-Path $soundTouch.Path 'readme.md')
) -DestinationPath (Join-Path $thirdParty 'SoundTouch-source.zip')
$resourcePads = Join-Path $target 'Contents\Resources\Pads'
New-Item -ItemType Directory -Path $resourcePads -Force | Out-Null
& robocopy.exe $library.Path $resourcePads /E /COPY:DAT /DCOPY:DAT /R:2 /W:2 /MT:8 | Out-Null
if ($LASTEXITCODE -ge 8) {
  throw "Falha ao copiar os MP3s: robocopy $LASTEXITCODE"
}
$resourceRemote = Join-Path $target 'Contents\Resources\Remote'
New-Item -ItemType Directory -Path $resourceRemote -Force | Out-Null
Copy-Item -LiteralPath $remoteFile.Path -Destination (Join-Path $resourceRemote 'Pads Worship Remote.exe')
$readme = Join-Path $dist 'LEIA-ME.txt'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination $readme
$remoteTarget = Join-Path $dist 'Pads Worship Remote.exe'
Copy-Item -LiteralPath $remoteFile.Path -Destination $remoteTarget
Compress-Archive -LiteralPath $target, $readme, $remoteTarget -DestinationPath $archive -CompressionLevel Fastest
$count = (Get-ChildItem -LiteralPath $resourcePads -Recurse -File -Filter '*.mp3').Count
Write-Output "VST3: $target"
Write-Output "ZIP: $archive"
Write-Output "Controle celular: $remoteTarget"
Write-Output "MP3s: $count"
$global:LASTEXITCODE = 0
