# Copies the built plugin into a runner's VISE plugins folder.
# Usage: .\tools\deploy.ps1 [-RunnerDir <folder with vodka.exe>] [-Config Debug|RelWithDebInfo] [-OverwriteIni]
# With enable_plugin_watch = true in the runner's vise.ini this also works while the game runs:
# VISE loads plugins from a shadow copy and swaps in the new build (VISE hot reload).
param(
    [string]$RunnerDir,
    [ValidateSet('Debug', 'RelWithDebInfo')][string]$Config = 'RelWithDebInfo',
    [switch]$OverwriteIni
)
. (Join-Path $PSScriptRoot 'common.ps1')

if (-not $RunnerDir) {
    $runners = @(Find-Runners)
    $pick = $runners | Where-Object Selected | Select-Object -First 1
    if (-not $pick) { $pick = $runners | Where-Object { $_.Id -eq 'vodka' } | Select-Object -First 1 }
    if (-not $pick) { throw 'No runner found. Pass -RunnerDir <folder with the runner exe>.' }
    $RunnerDir = $pick.Dir
    Write-Host "Runner: $($pick.Name) ($RunnerDir)"
}
if (-not (Test-Path (Join-Path $RunnerDir 'vise_core.dll'))) {
    throw "VISE is not installed in $RunnerDir. Install VISE there first (see README.md)."
}

# Whether vise.ini turns on native plugin reload (read at game start, so it must have been on then).
function Test-PluginWatch([string]$Dir) {
    $ini = Join-Path $Dir 'vise.ini'
    if (-not (Test-Path $ini)) { return $false }
    foreach ($l in Get-Content $ini) {
        if ($l -match '^\s*enable_plugin_watch\s*=\s*(true|1)\s*$') { return $true }
    }
    return $false
}

$running = Get-Process -ErrorAction SilentlyContinue | Where-Object {
    try { $_.Path -and ((Split-Path $_.Path -Parent) -eq (Resolve-Path $RunnerDir).Path) } catch { $false }
}
$hot = $false
if ($running) {
    if (-not (Test-PluginWatch $RunnerDir)) {
        throw "Close the game first ($($running[0].ProcessName) is running from $RunnerDir and enable_plugin_watch is off in vise.ini)."
    }
    $hot = $true
}

$build = Get-BuildDir $Config
$asi = Join-Path $build "$PluginName.asi"
if (-not (Test-Path $asi)) { throw "Not built yet: $asi. Run .\tools\build.ps1 -Config $Config" }

$plugins = Get-VisePluginsDir $RunnerDir
New-Item -ItemType Directory -Force $plugins | Out-Null

# The ini and pdb first: the new build reads its ini when VISE loads it.
$iniDst = Join-Path $plugins "$PluginName.ini"
if ($OverwriteIni -or -not (Test-Path $iniDst)) {
    Copy-Item (Join-Path $ProjectRoot "config\$PluginName.ini") $iniDst -Force
    Write-Host "Wrote default $iniDst"
} else {
    Write-Host "Kept your $iniDst (use -OverwriteIni to reset it)"
}
$pdb = Join-Path $build "$PluginName.pdb"
if (Test-Path $pdb) { Copy-Item $pdb $plugins -Force }

# The .asi last, under a temporary name, then renamed: the watcher never sees a half-written plugin.
$tmp = Join-Path $plugins "$PluginName.asi.deploying"
Copy-Item $asi $tmp -Force
Move-Item $tmp (Join-Path $plugins "$PluginName.asi") -Force

Write-Host "Deployed $Config build to $plugins" -ForegroundColor Green
if ($hot) {
    Write-Host "Game running: VISE swaps the new build in within a second or so. Check $(Join-Path $RunnerDir 'vise.log')."
} else {
    Write-Host "Start the game, then check $(Join-Path $RunnerDir 'vise.log') for [ManualTransmission] lines."
}
