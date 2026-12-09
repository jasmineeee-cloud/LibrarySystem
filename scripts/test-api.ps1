param([switch]$SkipBuild,[int]$Port=13374)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
. "$PSScriptRoot/isolated-database.ps1"
$tools=Resolve-LibraryToolchain -NeedMySql
if(-not $SkipBuild){& "$PSScriptRoot/build.ps1" -Bridge}
$repo=Split-Path $PSScriptRoot -Parent
$saved=@{};foreach($name in @('LIBRARY_DSN','LIBRARY_DATABASE','LIBRARY_CONFIG_FILE','LIBRARY_TEST_MODE','PATH')){$saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$context=$null
try {
 $context=Start-LibraryDemoDatabase -MySqlBin $tools.MySqlBin -Port $Port
 $env:LIBRARY_DSN=$context.Dsn;$env:LIBRARY_DATABASE=$context.Database;$env:LIBRARY_CONFIG_FILE="$($context.Run)/connection.ini";$env:LIBRARY_TEST_MODE='1'
 $env:PATH="$($tools.QtRoot)/bin;$($tools.CompilerRoot)/bin;"+$env:PATH
 & python "$PSScriptRoot/test_api_pilot.py" --bridge "$repo/build-bridge/release/LibraryBridge.exe"
 if($LASTEXITCODE){throw 'Pilot API checks failed'}
 Write-Output "Isolated API test artifacts: $($context.Run)"
} finally {
 Stop-LibraryDemoDatabase $context
 foreach($name in $saved.Keys){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}
}
