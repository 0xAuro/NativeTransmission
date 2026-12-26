param(
    [switch]$Fix,
    [switch]$SkipBuild,
    [switch]$AllowMissingTools
)

$ErrorActionPreference = 'Stop'

function Get-VsLlvmDirs {
    $dirs = @()
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $installPaths = & $vswhere -all -property installationPath 2>$null
        foreach ($ip in $installPaths) {
            if ($ip) {
                $dirs += (Join-Path $ip 'VC\Tools\Llvm\x64\bin')
                $dirs += (Join-Path $ip 'VC\Tools\Llvm\bin')
            }
        }
    }
    return $dirs
}

function Find-Tool {
    param(
        [string]$Name,
        [string[]]$Fallbacks
    )
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in $Fallbacks) {
        if ($p -and (Test-Path -LiteralPath $p)) { return $p }
    }
    return $null
}

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot '..')
Push-Location $repoRoot
try {
    Write-Host '==> Hygiene (no PII or disallowed references)'
    $p1 = 'g' + 'ta[[:space:]_-]*(vi|6|v|5)|grand[[:space:]]+theft|rock' + 'star|take-two|vice[[:space:]_-]+city|leo' + 'nida|cyber' + 'leek'
    $p2 = '[A-Za-z]:\\Users\\|/Users/[A-Za-z0-9._-]+/|/home/[A-Za-z0-9._-]+/'
    $p3 = ('\b(larp' + 'city|larp' + '[-_](hle|game|loader|more|sandwich|slop|viking)|cnf[-_]' + 'larp|vod' + 'ka|cor' + 'oq|kelva' + 'roq|dar' + 'ner|hust' + 'ler2|bog' + 'dy|americas' + 'launcher|ana' + 'chronic|game_scarlett' + '_master)\b')
    $hygieneHits = git grep -inE "($p1|$p2|$p3)" -- ':!LICENSE' ':!assets/*' ':!.github/workflows/ci.yml' ':!scripts/check.ps1'
    if ($LASTEXITCODE -eq 0 -and $hygieneHits) {
        $hygieneHits | ForEach-Object { Write-Error $_ }
        throw 'Hygiene check failed.'
    }

    Write-Host '==> UTF-8 BOM, ASCII control-byte, and U+FFFD check'
    $skipExt = @(
        '.png', '.jpg', '.jpeg', '.gif', '.ico', '.webp',
        '.woff2', '.ttf', '.otf', '.zip', '.asi', '.dll', '.exe', '.pdb'
    )
    $trackedFiles = git -c core.quotepath=false ls-files
    $byteErrors = @()
    foreach ($rel in $trackedFiles) {
        if (-not $rel) { continue }
        $ext = [System.IO.Path]::GetExtension($rel).ToLowerInvariant()
        if ($skipExt -contains $ext) { continue }
        $fullPath = Join-Path $repoRoot $rel
        if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) { continue }
        $bytes = [System.IO.File]::ReadAllBytes($fullPath)
        if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
            $byteErrors += "${rel}: leading UTF-8 BOM"
        }
        for ($i = 0; $i -lt $bytes.Length; $i++) {
            $b = $bytes[$i]
            if (($b -lt 0x20 -and $b -ne 0x09 -and $b -ne 0x0A -and $b -ne 0x0D) -or $b -eq 0x7F) {
                $byteErrors += ('{0}: raw ASCII control byte 0x{1:X2} at offset {2}' -f $rel, $b, $i)
                break
            }
            if ($b -eq 0xEF -and ($i + 2) -lt $bytes.Length -and $bytes[$i + 1] -eq 0xBF -and $bytes[$i + 2] -eq 0xBD) {
                $byteErrors += "${rel}: contains U+FFFD replacement character at offset ${i}"
                break
            }
        }
    }
    if ($byteErrors.Count -gt 0) {
        $byteErrors | ForEach-Object { Write-Host $_ -ForegroundColor Red }
        throw 'UTF-8 / control-byte hygiene check failed.'
    }

    Write-Host '==> NOLINT attribution check'
    $nolintHits = git grep -nE 'NOLINT(NEXTLINE|BEGIN)?(\s|$|[^(\s])' -- 'src/' 'tests/'
    if ($LASTEXITCODE -eq 0 -and $nolintHits) {
        $badNolint = @()
        foreach ($line in $nolintHits) {
            if ($line -notmatch 'NOLINT(NEXTLINE|BEGIN)?\([^)]+\)\s+--\s+\S') {
                $badNolint += $line
            }
        }
        if ($badNolint.Count -gt 0) {
            $badNolint | ForEach-Object { Write-Host $_ -ForegroundColor Red }
            throw 'Bare or unjustified NOLINT found. Use: // NOLINT(check-name) -- reason'
        }
    }

    Write-Host '==> Release script unit tests (.github/scripts)'
    $python = Find-Tool -Name 'python' -Fallbacks @()
    if (-not $python) {
        $python = Find-Tool -Name 'python3' -Fallbacks @()
    }
    if ($python) {
        & $python -B -m unittest discover -s .github/scripts -p 'test_*.py'
        if ($LASTEXITCODE -ne 0) { throw 'Python release script tests failed.' }
    } elseif ($AllowMissingTools) {
        Write-Host '==> python (skipped: -AllowMissingTools)'
    } else {
        throw 'python not found. Install Python or pass -AllowMissingTools.'
    }

    $vsLlvmDirs = Get-VsLlvmDirs
    $formatFallbacks = @()
    $tidyFallbacks = @()
    foreach ($d in $vsLlvmDirs) {
        $formatFallbacks += (Join-Path $d 'clang-format.exe')
        $tidyFallbacks += (Join-Path $d 'clang-tidy.exe')
    }
    $formatFallbacks += @(
        'C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\LLVM\bin\clang-format.exe'
    )
    $tidyFallbacks += @(
        'C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\LLVM\bin\clang-tidy.exe'
    )

    $clangFormat = Find-Tool -Name 'clang-format' -Fallbacks $formatFallbacks
    $sourceFiles = Get-ChildItem -Recurse -File -Path src, tests -Include *.cpp, *.hpp | Select-Object -ExpandProperty FullName
    if ($clangFormat) {
        if ($Fix) {
            Write-Host '==> clang-format -i (formatting src/ and tests/)'
            & $clangFormat -i @sourceFiles
            if ($LASTEXITCODE -ne 0) { throw 'clang-format -i failed.' }
        }
        Write-Host '==> clang-format --dry-run --Werror'
        & $clangFormat --dry-run --Werror @sourceFiles
        if ($LASTEXITCODE -ne 0) {
            throw 'Formatting check failed. Run scripts/check.ps1 -Fix to format.'
        }
    } elseif ($AllowMissingTools) {
        Write-Host '==> clang-format (skipped: -AllowMissingTools)'
    } else {
        throw 'clang-format not found. Install LLVM/VS Clang tools or pass -AllowMissingTools.'
    }

    $clangTidy = Find-Tool -Name 'clang-tidy' -Fallbacks $tidyFallbacks
    if ($clangTidy) {
        Write-Host '==> clang-tidy (src/core/)'
        $coreFiles = Get-ChildItem -File -Path src\core -Filter *.cpp | Select-Object -ExpandProperty FullName
        & $clangTidy --quiet @coreFiles -- -std=c++20 -Isrc
        if ($LASTEXITCODE -ne 0) { throw 'clang-tidy check failed.' }
    } elseif ($AllowMissingTools) {
        Write-Host '==> clang-tidy (skipped: -AllowMissingTools)'
    } else {
        throw 'clang-tidy not found. Install LLVM/VS Clang tools or pass -AllowMissingTools.'
    }

    if (-not $SkipBuild) {
        $cmake = Find-Tool -Name 'cmake' -Fallbacks @(
            'C:\Program Files\Microsoft Visual Studio\18\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe',
            'C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe',
            'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe',
            'C:\Program Files\CMake\bin\cmake.exe'
        )
        $ctest = Find-Tool -Name 'ctest' -Fallbacks @(
            'C:\Program Files\Microsoft Visual Studio\18\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe',
            'C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe',
            'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe',
            'C:\Program Files\CMake\bin\ctest.exe'
        )
        if (-not $cmake -or -not $ctest) { throw 'cmake/ctest not found.' }

        Write-Host '==> CMake configure + Release build (strict MSVC /W4 /WX)'
        & $cmake -B build -A x64 -DMT_BUILD_TESTS=ON -DMT_WARNINGS_AS_ERRORS=ON
        if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
        & $cmake --build build --config Release --parallel
        if ($LASTEXITCODE -ne 0) { throw 'CMake Release build failed.' }

        Write-Host '==> ctest (Release)'
        & $ctest --test-dir build -C Release --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }
    }

    Write-Host 'All local checks passed.'
} finally {
    Pop-Location
}
