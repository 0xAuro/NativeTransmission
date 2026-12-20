# Configure, build and test. Usage: .\tools\build.ps1 [-Config Debug|RelWithDebInfo] [-NoTests] [-Clean]
param(
    [ValidateSet('Debug', 'RelWithDebInfo')][string]$Config = 'RelWithDebInfo',
    [switch]$NoTests,
    [switch]$Clean
)
. (Join-Path $PSScriptRoot 'common.ps1')

$preset = if ($Config -eq 'Debug') { 'debug' } else { 'release' }
Push-Location $ProjectRoot
try {
    if ($Clean -and (Test-Path 'build\msvc')) { Remove-Item -Recurse -Force 'build\msvc' }
    & cmake --preset msvc
    if ($LASTEXITCODE -ne 0) { throw 'configure failed' }
    & cmake --build --preset $preset
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
    if (-not $NoTests) {
        & ctest --preset $preset
        if ($LASTEXITCODE -ne 0) { throw 'tests failed' }
    }
    Write-Host "`nBuilt: $(Join-Path (Get-BuildDir $Config) "$PluginName.asi")" -ForegroundColor Green
} finally {
    Pop-Location
}
