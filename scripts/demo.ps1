# Single entry point to build and verify a disposable sample environment.
param([switch]$CheckOnly,[switch]$VerifyBackend,[switch]$Run,[int]$Port=13373)
$ErrorActionPreference='Stop'
& "$PSScriptRoot/check-environment.ps1" -Database
if($CheckOnly){return}
if($VerifyBackend){& "$PSScriptRoot/test-backend.ps1"}else{& "$PSScriptRoot/build.ps1"}
Write-Output 'Build/check completed. For the application, configure your own DSN following docs/GETTING_STARTED.md.'
if($Run){
 . "$PSScriptRoot/toolchain.ps1"
 . "$PSScriptRoot/isolated-database.ps1"
 $tools=Resolve-LibraryToolchain -NeedMySql
 $repo=Split-Path $PSScriptRoot -Parent
 $saved=@{};foreach($name in @('LIBRARY_DSN','LIBRARY_DATABASE','LIBRARY_CONFIG_FILE','PATH')){$saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
 $context=$null
 try {
  $context=Start-LibraryDemoDatabase -MySqlBin $tools.MySqlBin -Port $Port
  $env:LIBRARY_DSN=$context.Dsn;$env:LIBRARY_DATABASE=$context.Database;$env:LIBRARY_CONFIG_FILE="$($context.Run)/connection.ini"
  $env:PATH="$($tools.QtRoot)/bin;$($tools.CompilerRoot)/bin;"+$env:PATH
  Write-Output "Disposable demo: $($context.Run). Closing the app shuts down this MySQL instance."
  $app=Start-Process "$repo/build-release/release/LibrarySystem.exe" -PassThru
  $app.WaitForExit()
 } finally {
  Stop-LibraryDemoDatabase $context
  foreach($name in $saved.Keys){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}
 }
}
