[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = Join-Path $root 'release'
& (Join-Path $root 'build.cmd')
if ($LASTEXITCODE) { throw 'Native build failed' }
$exe = Join-Path $target 'DownloadOnly.exe'
$version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
if ($version -ne '1.0.0') { throw 'Unexpected application version' }
$zip = Join-Path $target "SoftDownload-v$version-windows-x64.zip"
$items = @($exe)
foreach ($name in 'README.md','README.en.md','third-party.txt','docs') {
    $items += Join-Path $root $name
}
Compress-Archive -LiteralPath $items -DestinationPath $zip -Force
$hashes = foreach ($file in $exe, $zip) {
    $sha = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
    "$sha  $([IO.Path]::GetFileName($file))"
}
$hashes | Set-Content -LiteralPath (Join-Path $root 'build\SHA256SUMS.txt') -Encoding Ascii
$hashes
