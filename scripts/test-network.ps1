param([Parameter(Mandatory)][string]$RunDirectory,[int]$Port=13371)
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$resolved=[IO.Path]::GetFullPath($RunDirectory)
$root=[IO.Path]::GetFullPath((Join-Path $repo 'test-runs'))+[IO.Path]::DirectorySeparatorChar
if(-not $resolved.StartsWith($root,[StringComparison]::OrdinalIgnoreCase)){throw 'Only the isolated test-runs directory is allowed'}
$expected=(Join-Path $resolved 'data').Replace('\','/')
$owned=@(Get-CimInstance Win32_Process -Filter "Name='mysqld.exe'" | Where-Object {$_.CommandLine -and $_.CommandLine.Replace('\','/').Contains("--datadir=$expected") -and $_.CommandLine.Contains("--port=$Port")})
if(-not $owned.Count){throw 'Cannot verify ownership of the isolated MySQL process'}
$sql=Get-Content (Join-Path $resolved 'init.sql') -Raw
$database=[regex]::Match($sql,'CREATE DATABASE IF NOT EXISTS (library_test_[a-f0-9]+)').Groups[1].Value
if(-not $database){throw 'Missing isolated schema name'}
$connection="Driver={MySQL ODBC 8.0 Unicode Driver};Server=127.0.0.1;Port=$Port;UID=root;Database=$database;"
$observer=New-Object System.Data.Odbc.OdbcConnection $connection
$victim=New-Object System.Data.Odbc.OdbcConnection $connection
$table='reliability_network_'+[guid]::NewGuid().ToString('N').Substring(0,10)
try {
 $observer.Open();$victim.Open();$cmd=$observer.CreateCommand();$cmd.CommandText="CREATE TABLE $table(id INT PRIMARY KEY) ENGINE=InnoDB";[void]$cmd.ExecuteNonQuery()
 $probe=$victim.CreateCommand();$probe.CommandText='SELECT CONNECTION_ID()';$id=[long]$probe.ExecuteScalar()
 $tx=$victim.BeginTransaction();$probe.Transaction=$tx;$probe.CommandText="INSERT INTO $table VALUES(1)";[void]$probe.ExecuteNonQuery()
 $cmd.CommandText="KILL CONNECTION $id";[void]$cmd.ExecuteNonQuery()
 $cmd.CommandText="SELECT COUNT(*) FROM $table";$count=[int]$cmd.ExecuteScalar()
 $result=[pscustomobject]@{Test='connection_loss_rolls_back_uncommitted_write';Passed=($count -eq 0);RemainingRows=$count}
 $result|ConvertTo-Json|Set-Content (Join-Path $resolved 'network-failure.json') -Encoding utf8
 if($count -ne 0){throw 'Disconnected transaction was not rolled back'}
} finally {
 if($observer.State -eq 'Open'){$cmd.CommandText="DROP TABLE IF EXISTS $table";[void]$cmd.ExecuteNonQuery()}
 $victim.Dispose();$observer.Dispose()
}
