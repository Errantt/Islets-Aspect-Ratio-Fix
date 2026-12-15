# Configure, build (Release) and run the tests for both architectures:
#   build\   x64   (Epic)
#   build32\ Win32 (Steam; options.ini Usex64=False)
param([string]$Filter = "", [ValidateSet("all", "x64", "Win32")][string]$Arch = "all")
$ErrorActionPreference = "Stop"
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$env:PATH = "$cmake;$env:PATH"
$targets = @(@{ A = "x64"; Dir = "build" }, @{ A = "Win32"; Dir = "build32" }) | Where-Object { $Arch -eq "all" -or $_.A -eq $Arch }
Push-Location $PSScriptRoot
try {
    foreach ($t in $targets) {
        Write-Host "=== $($t.A) ==="
        cmake -S . -B $t.Dir -G "Visual Studio 18 2026" -A $t.A | Out-Null
        if ($LASTEXITCODE) { throw "configure failed ($($t.A))" }
        cmake --build $t.Dir --config Release -- /nologo /v:minimal
        if ($LASTEXITCODE) { throw "build failed ($($t.A))" }
        if ($Filter) { ctest --test-dir $t.Dir -C Release --output-on-failure -R $Filter }
        else { ctest --test-dir $t.Dir -C Release --output-on-failure }
        if ($LASTEXITCODE) { throw "tests failed ($($t.A))" }
    }
    exit 0
} finally { Pop-Location }
