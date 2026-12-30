param([switch]$Console, [switch]$Package)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location -LiteralPath $root
if ($Console -and $Package) {
    throw 'Package is only available for the release build (without -Console).'
}

$zig = $env:ZIG
if (-not $zig) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { $zig = $cmd.Source }
}
if (-not $zig) {
    $py = Get-Command python -ErrorAction SilentlyContinue
    if ($py) {
        $found = & $py.Source -c "import os,ziglang; print(os.path.join(os.path.dirname(ziglang.__file__),'zig.exe'))" 2>$null
        if ($found -and (Test-Path -LiteralPath $found)) { $zig = $found }
    }
}
if (-not $zig -or -not (Test-Path -LiteralPath $zig)) {
    throw 'zig not found. Install ziglang (pip install ziglang) or set ZIG to zig.exe.'
}

$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $root '.zig-cache'
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $root '.zig-cache-local'

$sources = @(
    'src/main.cpp', 'src/app.cpp', 'src/app_ui.cpp', 'src/audio.cpp',
    'src/renderer.cpp', 'src/atlas.cpp', 'src/data.cpp', 'src/stb_image_impl.cpp',
    'src/smtc.cpp', 'src/discord_rpc.cpp'
)
$flags = @('-std=c++20', '-Os', '-ffunction-sections', '-fdata-sections', '-fno-rtti',
           '-target', 'x86_64-windows-gnu', '-Isrc', '-Wl,--gc-sections')
$libs = @(
    '-ld3d11', '-ldxgi', '-ld3dcompiler_47', '-luser32', '-lgdi32', '-ldwmapi',
    '-lwinhttp', '-lbcrypt', '-lcrypt32', '-lxaudio2_8', '-lmfplat', '-lmfreadwrite',
    '-lole32', '-lshell32', '-lwinmm',
    '-lapi-ms-win-core-winrt-l1-1-0', '-lapi-ms-win-core-winrt-string-l1-1-0'
)

New-Item -ItemType Directory -Force -Path (Join-Path $root 'dist') | Out-Null
if ($Console) {
    $flags += '-DYMAUI_CONSOLE'
    $out = 'dist\Ymaui-dev.exe'
} else {
    $flags += '-Wl,--subsystem,windows'
    $out = 'dist\Ymaui.exe'
}

New-Item -ItemType Directory -Force -Path (Join-Path $root '.zig-cache') | Out-Null
$resource = Join-Path $root '.zig-cache\Ymaui.res'
& $zig rc /fo $resource (Join-Path $root 'src\Ymaui.rc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $zig c++ @flags @sources $resource -o $out @libs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$distAssets = Join-Path $root 'dist\assets'
if (Test-Path -LiteralPath $distAssets) {
    Remove-Item -LiteralPath $distAssets -Recurse -Force
}
Copy-Item -LiteralPath (Join-Path $root 'assets') -Destination $distAssets -Recurse -Force
Write-Output "Built $out"

if ($Package) {
    $version = (Get-Content -LiteralPath (Join-Path $root 'VERSION') -Raw).Trim()
    if (-not $version) { throw 'VERSION is empty' }
    $releaseDir = Join-Path $root 'release'
    $stage = Join-Path $releaseDir 'stage'
    if (Test-Path -LiteralPath $stage) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $stage | Out-Null
    Copy-Item -LiteralPath (Join-Path $root 'dist\Ymaui.exe') -Destination $stage
    Copy-Item -LiteralPath (Join-Path $root 'dist\assets') -Destination $stage -Recurse
    foreach ($doc in @('README.md', 'README.en.md', 'LICENSE',
                       'THIRD_PARTY_NOTICES.md', 'THIRD_PARTY_NOTICES.en.md',
                       'CHANGELOG.md', 'CHANGELOG.en.md', 'CONTRIBUTING.md',
                       'CONTRIBUTING.en.md', 'SECURITY.md', 'SECURITY.en.md',
                       'VERSION', 'Install.bat')) {
        $docPath = Join-Path $root $doc
        if (Test-Path -LiteralPath $docPath) {
            Copy-Item -LiteralPath $docPath -Destination $stage
        }
    }
    $screenshots = Join-Path $root 'docs\screenshots'
    if (Test-Path -LiteralPath $screenshots) {
        $stageDocs = Join-Path $stage 'docs'
        New-Item -ItemType Directory -Force -Path $stageDocs | Out-Null
        Copy-Item -LiteralPath $screenshots -Destination $stageDocs -Recurse -Force
    }
    $zip = Join-Path $releaseDir "Ymaui-$version-win64.zip"
    if (Test-Path -LiteralPath $zip) {
        Remove-Item -LiteralPath $zip -Force
    }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -Force
    Remove-Item -LiteralPath $stage -Recurse -Force
    $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path -Leaf $zip)" | Set-Content -LiteralPath "$zip.sha256" -Encoding ascii
    Write-Output "Packaged release\$(Split-Path -Leaf $zip) (SHA256 $hash)"
}
