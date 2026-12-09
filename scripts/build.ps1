param(
 [string]$QtRoot,
 [string]$CompilerRoot,
 [switch]$Tests,
 [switch]$Backend,
 [switch]$DashboardUi,
 [switch]$Bridge
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
$resolvedTools=Resolve-LibraryToolchain -QtRoot $QtRoot -CompilerRoot $CompilerRoot
$QtRoot=$resolvedTools.QtRoot;$CompilerRoot=$resolvedTools.CompilerRoot

$repo=Split-Path $PSScriptRoot -Parent
$env:PATH="$QtRoot\bin;$CompilerRoot\bin;"+$env:PATH
$target=if($Bridge){'tests\LibraryBridge.pro'}elseif($DashboardUi){'tests\DashboardUiTests.pro'}elseif($Backend){'tests\BackendTests.pro'}elseif($Tests){'tests\LibrarySystemTests.pro'}else{'LibrarySystem.pro'}
$build=Join-Path $repo $(if($Bridge){'build-bridge'}elseif($DashboardUi){'build-dashboard-ui'}elseif($Backend){'build-backend'}elseif($Tests){'build-tests'}else{'build-release'})
New-Item -ItemType Directory -Path $build -Force | Out-Null
Push-Location $build
try {
 & "$QtRoot\bin\qmake.exe" (Join-Path $repo $target) 'CONFIG+=release' 'CONFIG-=debug'
 if($LASTEXITCODE -ne 0){throw 'qmake failed'}
 & "$CompilerRoot\bin\mingw32-make.exe" -j4
 if($LASTEXITCODE -ne 0){throw 'Compilation failed'}
} finally {Pop-Location}
