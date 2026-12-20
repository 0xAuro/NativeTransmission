# Shared helpers for the tools\*.ps1 scripts (Windows PowerShell 5.1 compatible).

$ErrorActionPreference = 'Stop'

$script:ProjectRoot = Split-Path -Parent $PSScriptRoot
$script:PluginName  = 'ManualTransmission'
$script:LauncherDir = Join-Path $env:LOCALAPPDATA 'AmericasLauncher'

function Get-LauncherConfig {
    $path = Join-Path $script:LauncherDir 'config.json'
    if (Test-Path $path) { return Get-Content $path -Raw | ConvertFrom-Json }
    return $null
}

# Game exe: AmericasLauncher's GameExe, else ..\..\game beside this dev folder.
function Find-GameExe {
    $cfg = Get-LauncherConfig
    if ($cfg -and $cfg.GameExe -and (Test-Path $cfg.GameExe)) { return $cfg.GameExe }
    $guess = Join-Path $script:ProjectRoot '..\..\game\game_scarlett_master.exe'
    if (Test-Path $guess) { return (Resolve-Path $guess).Path }
    return $null
}

# Runner folders AmericasLauncher built: sources\<id>\target\release\<exe>.
function Find-Runners {
    $cfg = Get-LauncherConfig
    $roots = @()
    if ($cfg -and $cfg.CustomRunnersDir) { $roots += $cfg.CustomRunnersDir }
    $roots += (Join-Path $script:LauncherDir 'sources')
    $found = @()
    foreach ($root in $roots) {
        if (-not (Test-Path $root)) { continue }
        foreach ($src in Get-ChildItem $root -Directory) {
            $rel = Join-Path $src.FullName 'target\release'
            if (-not (Test-Path $rel)) { continue }
            $exe = Get-ChildItem $rel -Filter *.exe -File |
                Where-Object { $_.BaseName -match '^(vodka|larp|victory|revictory|darner)' } |
                Select-Object -First 1
            if (-not $exe) { continue }
            $name = $src.Name
            if ($cfg -and $cfg.CustomRunnerNames -and $cfg.CustomRunnerNames.$name) { $name = $cfg.CustomRunnerNames.$name }
            $found += [pscustomobject]@{
                Id       = $src.Name
                Name     = $name
                Dir      = $rel
                Exe      = $exe.FullName
                Selected = ($cfg -and $cfg.SelectedRunnerId -eq $src.Name)
                HasVise  = (Test-Path (Join-Path $rel 'vise_core.dll'))
            }
        }
    }
    return $found
}

# VISE's plugins folder for a runner dir, honouring plugins_dir in vise.ini.
function Get-VisePluginsDir([string]$RunnerDir) {
    $rel = 'plugins'
    $ini = Join-Path $RunnerDir 'vise.ini'
    if (Test-Path $ini) {
        foreach ($line in Get-Content $ini) {
            $l = ($line -split '[;#]')[0]
            if ($l -match '^\s*plugins_dir\s*=\s*(.+?)\s*$') { $rel = $Matches[1] }
        }
    }
    return Join-Path $RunnerDir $rel
}

function Get-BuildDir([string]$Config) {
    return Join-Path $script:ProjectRoot "build\msvc\$Config"
}

function Write-Ok([string]$m)   { Write-Host "  [ok]   $m" -ForegroundColor Green }
function Write-Warn2([string]$m){ Write-Host "  [warn] $m" -ForegroundColor Yellow }
function Write-Bad([string]$m)  { Write-Host "  [missing] $m" -ForegroundColor Red }
