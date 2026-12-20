# Builds RelWithDebInfo and zips a drag-and-drop release into dist\.
. (Join-Path $PSScriptRoot 'common.ps1')

& (Join-Path $PSScriptRoot 'build.ps1') -Config RelWithDebInfo

$version = (Select-String -Path (Join-Path $ProjectRoot 'CMakeLists.txt') -Pattern '^\s*VERSION\s+([0-9.]+)').Matches[0].Groups[1].Value
$dist  = Join-Path $ProjectRoot 'dist'
$stage = Join-Path $dist "stage\$PluginName-$version"
if (Test-Path (Join-Path $dist 'stage')) { Remove-Item -Recurse -Force (Join-Path $dist 'stage') }
$plugins = Join-Path $stage 'plugins'
$docs = Join-Path $plugins $PluginName
New-Item -ItemType Directory -Force $docs | Out-Null

$build = Get-BuildDir 'RelWithDebInfo'
Copy-Item (Join-Path $build "$PluginName.asi") $plugins
Copy-Item (Join-Path $ProjectRoot "config\$PluginName.ini") $plugins
Copy-Item (Join-Path $ProjectRoot 'LICENSE') (Join-Path $docs 'LICENSE.txt')
Copy-Item (Join-Path $ProjectRoot 'CREDITS.md') $docs
Copy-Item (Join-Path $ProjectRoot 'README.md') $docs
# MinHook is linked into the .asi; its BSD-2-Clause licence asks for its notice beside the binary.
$minhookLicense = Join-Path $ProjectRoot 'build\msvc\_deps\minhook-src\LICENSE.txt'
if (-not (Test-Path $minhookLicense)) { throw "MinHook's LICENSE.txt not found at $minhookLicense" }
Copy-Item $minhookLicense (Join-Path $docs 'MinHook-LICENSE.txt')

$zip = Join-Path $dist "$PluginName-$version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
# Symbols are kept apart from the player zip, for reading crash reports.
Copy-Item (Join-Path $build "$PluginName.pdb") (Join-Path $dist "$PluginName-$version.pdb") -Force
Write-Host "Packaged $zip" -ForegroundColor Green
