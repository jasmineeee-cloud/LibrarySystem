param(
 [string]$MySqlBin,
 [string]$QtRoot,
 [string]$CompilerRoot,
 [int]$Port=13371,
 [switch]$SkipBuild,
 [switch]$BackupOnly,
 [switch]$ReliabilityOnly,
 [switch]$ExportOnly
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
$resolvedTools=Resolve-LibraryToolchain -QtRoot $QtRoot -CompilerRoot $CompilerRoot -MySqlBin $MySqlBin -NeedMySql
$QtRoot=$resolvedTools.QtRoot;$CompilerRoot=$resolvedTools.CompilerRoot
$MySqlBin=$resolvedTools.MySqlBin

$repo=Split-Path $PSScriptRoot -Parent
if(-not $SkipBuild){& "$PSScriptRoot\build.ps1" -QtRoot $QtRoot -CompilerRoot $CompilerRoot -Tests}
if(Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue){throw 'Test port is already in use; choose a different -Port.'}
$run=Join-Path $repo ('test-runs\'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$run\data" -Force | Out-Null
$datadir=($run+'\data').Replace('\','/')
& "$MySqlBin\mysqld.exe" --no-defaults --initialize-insecure "--datadir=$datadir" "--log-error=$run\initialize.log"
if($LASTEXITCODE -ne 0){throw 'Isolated MySQL initialization failed; see initialize.log'}
$server=$null
$oldDsn=$env:LIBRARY_DSN;$oldDatabase=$env:LIBRARY_DATABASE;$oldMode=$env:LIBRARY_TEST_MODE;$oldConfig=$env:LIBRARY_CONFIG_FILE
try {
 $server=Start-Process -FilePath "$MySqlBin\mysqld.exe" -ArgumentList @('--no-defaults',"--datadir=$datadir",'--bind-address=127.0.0.1',"--port=$Port",'--mysqlx=OFF',"--log-error=$run\server.log",'--default-time-zone=+08:00') -WindowStyle Hidden -PassThru
 $ready=$false
 for($i=0;$i -lt 40;$i++){
  & "$MySqlBin\mysqladmin.exe" --no-defaults --protocol=TCP '--host=127.0.0.1' --connect-timeout=2 "-P$Port" -uroot ping 2>$null | Out-Null
  if($LASTEXITCODE -eq 0){$ready=$true;break}
  if($server.HasExited){throw 'Isolated server exited; see server.log'}
  Start-Sleep -Milliseconds 500
 }
 if(-not $ready){throw 'Isolated server startup timed out'}
 $database='library_test_'+[guid]::NewGuid().ToString('N').Substring(0,12)
 $sql=(Get-Content "$repo\database\00_schema_v2.sql" -Raw -Encoding UTF8)+"`n"+(Get-Content "$repo\database\01_demo_data.sql" -Raw -Encoding UTF8)
 $sql.Replace('library_db',$database) | Set-Content "$run\init.sql" -Encoding utf8
 $import=Start-Process -FilePath "$MySqlBin\mysql.exe" -ArgumentList @('--no-defaults','--protocol=TCP','--host=127.0.0.1','--connect-timeout=2',"-P$Port",'-uroot','--default-character-set=utf8mb4') -RedirectStandardInput "$run\init.sql" -RedirectStandardOutput "$run\import.log" -RedirectStandardError "$run\import-error.log" -WindowStyle Hidden -Wait -PassThru
 if($import.ExitCode -ne 0){throw 'Sample import failed; see import-error.log'}
 & "$PSScriptRoot\test-network.ps1" -RunDirectory $run -Port $Port
 $env:PATH="$QtRoot\bin;$CompilerRoot\bin;"+$env:PATH
 $env:LIBRARY_TEST_MODE='1';$env:LIBRARY_DATABASE=$database
 $env:LIBRARY_DSN="DRIVER={MySQL ODBC 8.0 Unicode Driver};SERVER=127.0.0.1;PORT=$Port;UID=root;DATABASE=$database;"
 $env:LIBRARY_CONFIG_FILE="$run\connection.ini"
 $testArguments=@("$run\screenshots");if($BackupOnly){$testArguments+="--backup-only"};if($ReliabilityOnly){$testArguments+="--reliability-only"};if($ExportOnly){$testArguments+="--export-only"}
 & "$repo\build-tests\release\LibrarySystemTests.exe" @testArguments *> "$run\results.log"
 $result=$LASTEXITCODE
 Get-Content "$run\results.log" -Tail 12
 Write-Output "Test artifacts: $run"
 if($result -ne 0){throw "Integration tests failed with exit code $result"}
} finally {
 $env:LIBRARY_DSN=$oldDsn;$env:LIBRARY_DATABASE=$oldDatabase;$env:LIBRARY_TEST_MODE=$oldMode;$env:LIBRARY_CONFIG_FILE=$oldConfig
 if($server -and -not $server.HasExited){
  & "$MySqlBin\mysqladmin.exe" --no-defaults --protocol=TCP '--host=127.0.0.1' --connect-timeout=2 "-P$Port" -uroot shutdown 2>$null | Out-Null
  if(-not $server.WaitForExit(10000)){Stop-Process -Id $server.Id}
 }
}






