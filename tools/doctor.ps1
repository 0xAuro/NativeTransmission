# Checks the dev tools, the game, the runners and whether VISE is installed. Changes nothing.
. (Join-Path $PSScriptRoot 'common.ps1')

Write-Host "Tools"
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = $null
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if ($vs) { Write-Ok "MSVC (VC tools): $vs" } else { Write-Bad 'Visual Studio 2022 with the Desktop C++ workload (winget install Microsoft.VisualStudio.2022.BuildTools)' }

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmake) {
    $v = ((& cmake --version) | Select-Object -First 1) -replace 'cmake version ', ''
    if ([version]($v -replace '[^0-9.].*$', '') -ge [version]'3.24') { Write-Ok "CMake $v" } else { Write-Bad "CMake 3.24+ (found $v)" }
} else { Write-Bad 'CMake (winget install Kitware.CMake)' }

if (Get-Command git -ErrorAction SilentlyContinue) { Write-Ok ((& git --version) -join '') } else { Write-Bad 'Git (winget install Git.Git)' }
if (Get-Command clang-format -ErrorAction SilentlyContinue) { Write-Ok 'clang-format' } else { Write-Warn2 'clang-format not on PATH (optional)' }

Write-Host "`nGame"
$game = Find-GameExe
if ($game) { Write-Ok $game } else { Write-Bad 'game_scarlett_master.exe not found' }

Write-Host "`nRunners (AmericasLauncher)"
$runners = @(Find-Runners)
if ($runners.Count -eq 0) { Write-Warn2 'no built runner found under AmericasLauncher\sources' }
foreach ($r in $runners) {
    $sel = if ($r.Selected) { ' (selected in launcher)' } else { '' }
    Write-Host "  $($r.Name)$sel  $($r.Exe)"
    if ($r.HasVise) {
        Write-Ok "VISE installed; plugins: $(Get-VisePluginsDir $r.Dir)"
        $log = Join-Path $r.Dir 'vise.log'
        if (Test-Path $log) {
            $hits = Select-String -Path $log -Pattern 'matched target image|ManualTransmission' | Select-Object -Last 5
            foreach ($h in $hits) { Write-Host "         vise.log: $($h.Line.Trim())" }
        }
    } else {
        Write-Warn2 'VISE not installed here (VODKA: Mods -> VISE, or Install-VISE.cmd from the VISE release)'
    }
}

Write-Host "`nBuild"
foreach ($c in 'RelWithDebInfo', 'Debug') {
    $asi = Join-Path (Get-BuildDir $c) "$PluginName.asi"
    if (Test-Path $asi) { Write-Ok "$c : $asi ($((Get-Item $asi).LastWriteTime))" }
}
