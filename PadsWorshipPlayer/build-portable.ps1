param([string]$OutputDirectory = (Join-Path $PSScriptRoot 'build\publish'))

$ErrorActionPreference = 'Stop'
$localDotnet = Join-Path $PSScriptRoot '.tools\dotnet\dotnet.exe'
$dotnet = if (Test-Path -LiteralPath $localDotnet) { $localDotnet } else {
  (Get-Command dotnet.exe -ErrorAction Stop).Source
}
$project = Join-Path $PSScriptRoot 'PadsWorshipPlayer.csproj'

& $dotnet publish $project -c Release -r win-x64 --self-contained true `
  -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true `
  -o $OutputDirectory
if ($LASTEXITCODE -ne 0) {
  throw "A publicação do executável falhou (dotnet $LASTEXITCODE)."
}

Write-Output "Executável portátil: $(Join-Path $OutputDirectory 'PadsWorshipPlayer.exe')"
