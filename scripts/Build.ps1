# Build and package the Windows x64 UE4SS Lite module.
[CmdletBinding()]
param(
    [string]$GameExe = 'D:/Steam/steamapps/common/Deep Rock Galactic/FSD/Binaries/Win64/FSD-Win64-Shipping.exe',
    [string]$MinHookRoot = (Join-Path $PSScriptRoot '../../EnemyWaveIndicator/third_party/MinHook'),
    [string]$BindingRoot = (Join-Path $PSScriptRoot '../../EnemyWaveIndicator/mods/EnemyWaveNativeProbe'),
    [string]$BuildDirectory = (Join-Path $PSScriptRoot ('../../agent/codex/GrabberGrabFix/build-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')))
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$source = Join-Path $project 'src/main.cpp'
$verifier = Join-Path $PSScriptRoot 'VerifyBindings.cpp'
$sourceRoot = Join-Path $project 'src'
# Keep the installable ZIP and build receipt on the public release version.
$version = '0.1.1'
$game = (Resolve-Path -LiteralPath $GameExe).Path

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsPath = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vsPath) { throw 'Install Visual Studio Desktop development with C++ and a Windows SDK.' }
& (Join-Path $vsPath 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Host

$minHook = (Resolve-Path -LiteralPath $MinHookRoot).Path
$bindings = (Resolve-Path -LiteralPath $BindingRoot).Path
$include = Join-Path $minHook 'include'
$minHookSources = @('src/buffer.c', 'src/hook.c', 'src/trampoline.c', 'src/hde/hde64.c') | ForEach-Object { Join-Path $minHook $_ }
$minHookObjects = @('buffer.obj', 'hook.obj', 'trampoline.obj', 'hde64.obj')
$build = (New-Item -ItemType Directory -Path $BuildDirectory -Force).FullName
$dist = (New-Item -ItemType Directory -Path (Join-Path $project 'dist') -Force).FullName

Push-Location -LiteralPath $build
try {
    & cl.exe /nologo /O2 /MT /W3 /c @minHookSources 2>&1 | Tee-Object build-minhook.log | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "MinHook build failed in $build" }

    & cl.exe /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX /utf-8 /LD "/I$include" "/I$bindings" $source @minHookObjects /link /OUT:main.dll /INCREMENTAL:NO 2>&1 |
        Tee-Object build-mod.log | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Mod build failed in $build" }

    & cl.exe /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX /utf-8 "/I$sourceRoot" "/I$bindings" $verifier /link /OUT:verify-bindings.exe /INCREMENTAL:NO 2>&1 |
        Tee-Object build-verifier.log | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Binding verifier build failed in $build" }
    & .\verify-bindings.exe $game 2>&1 | Tee-Object verify-bindings.log | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "The selected Steam executable failed the binding check in $build" }

    & dumpbin.exe /headers /exports /dependents main.dll | Set-Content -LiteralPath pe-inspection.txt -Encoding utf8
    if ($LASTEXITCODE -ne 0) { throw 'Failed to inspect the DLL headers and exports.' }

    # Include the dependency notices while keeping main.dll at the ZIP root.
    $license = Join-Path $build 'LICENSES.txt'
    $bindingLicense = Join-Path $bindings '../../LICENSE'
    $notices = @((Get-Content -LiteralPath (Join-Path $minHook 'LICENSE.txt') -Raw),
        (Get-Content -LiteralPath $bindingLicense -Raw))
    Set-Content -LiteralPath $license -Value ($notices -join "`r`n`r`n") -Encoding utf8
    $dll = Join-Path $build 'main.dll'
    $zip = Join-Path $dist "GrabberGrabFix-$version.zip"
    Compress-Archive -LiteralPath @($dll, (Join-Path $project 'README.md'), $license) -DestinationPath $zip -Force

    [ordered]@{
        Version = $version
        GameSHA256 = (Get-FileHash -LiteralPath $game).Hash
        DllSHA256 = (Get-FileHash -LiteralPath $dll).Hash
        ZipSHA256 = (Get-FileHash -LiteralPath $zip).Hash
        Package = $zip
    } | ConvertTo-Json | Set-Content -LiteralPath build-receipt.json -Encoding utf8
    Write-Output "Package $zip"
    Write-Output "Build evidence $build"
} finally {
    Pop-Location
}
