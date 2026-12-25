param(
    [switch]$Fix,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'

function Find-Tool {
    param(
        [string]$Name,
        [string[]]$Fallbacks
    )
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in $Fallbacks) {
        if (Test-Path $p) { return $p }
    }
    return $null
}

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot '..')
Push-Location $repoRoot
try {
    Write-Host '==> Hygiene (no PII or disallowed title references)'
    $p1 = 'g' + 'ta[[:space:]_-]*(vi|6|v)|grand[[:space:]]+theft|rock' + 'star|take-two|vice[[:space:]_-]+city|leo' + 'nida|cyber' + 'leek'
    $p2 = '[A-Za-z]:\\Users\\|/Users/[A-Za-z0-9._-]+/'
    $hygieneHits = git grep -inE "($p1|$p2)" -- ':!LICENSE' ':!assets/*' ':!.github/workflows/ci.yml' ':!scripts/check.ps1'
    if ($LASTEXITCODE -eq 0 -and $hygieneHits) {
        $hygieneHits | ForEach-Object { Write-Error $_ }
        throw 'Hygiene check failed.'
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

    $clangFormat = Find-Tool -Name 'clang-format' -Fallbacks @(
        'C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-format.exe',
        'C:\Program Files\LLVM\bin\clang-format.exe'
    )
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
    } else {
        Write-Host '==> clang-format (skipped locally: clang-format not installed; enforced in CI)'
    }

    $clangTidy = Find-Tool -Name 'clang-tidy' -Fallbacks @(
        'C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-tidy.exe',
        'C:\Program Files\LLVM\bin\clang-tidy.exe'
    )
    if ($clangTidy) {
        Write-Host '==> clang-tidy (src/core/)'
        $coreFiles = Get-ChildItem -File -Path src\core -Filter *.cpp | Select-Object -ExpandProperty FullName
        & $clangTidy --quiet @coreFiles -- -std=c++20 -Isrc
        if ($LASTEXITCODE -ne 0) { throw 'clang-tidy check failed.' }
    } else {
        Write-Host '==> clang-tidy (skipped locally: clang-tidy not installed; enforced in CI)'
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

        Write-Host '==> CMake configure + Release build (/W4 /WX)'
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
