# Owns only a new data directory under test-runs and a dedicated loopback port.
function Start-LibraryDemoDatabase {
 param([Parameter(Mandatory)][string]$MySqlBin,[int]$Port=13373)
 $repo=Split-Path $PSScriptRoot -Parent
 if(Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue){throw "Port $Port is already in use"}
 $run=Join-Path $repo ('test-runs/'+[guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Path "$run/data" -Force | Out-Null
 $data=([IO.Path]::GetFullPath("$run/data")).Replace('\','/')
 $process=$null
 try {
  & "$MySqlBin/mysqld.exe" --no-defaults --initialize-insecure "--datadir=$data" "--log-error=$run/initialize.log"
  if($LASTEXITCODE){throw 'Demo MySQL initialization failed'}
  $process=Start-Process "$MySqlBin/mysqld.exe" -ArgumentList @('--no-defaults',"--datadir=$data",'--bind-address=127.0.0.1',"--port=$Port",'--mysqlx=OFF',"--log-error=$run/server.log",'--default-time-zone=+08:00') -WindowStyle Hidden -PassThru
  $ready=$false
  for($i=0;$i -lt 40;$i++){
   & "$MySqlBin/mysqladmin.exe" --no-defaults --protocol=TCP --host=127.0.0.1 "-P$Port" -uroot ping 2>$null | Out-Null
   if($LASTEXITCODE -eq 0){$ready=$true;break}
   if($process.HasExited){throw 'Demo MySQL exited'}
   Start-Sleep -Milliseconds 500
  }
  if(-not $ready){throw 'Demo MySQL startup timed out'}
  $database='library_test_'+[guid]::NewGuid().ToString('N').Substring(0,12)
  $sql=(Get-Content "$repo/database/00_schema_v2.sql" -Raw -Encoding UTF8)+"`n"+(Get-Content "$repo/database/01_demo_data.sql" -Raw -Encoding UTF8)+"`n"+(Get-Content "$repo/database/02_reading_discovery.sql" -Raw -Encoding UTF8)
  $sql.Replace('library_db',$database) | Set-Content "$run/init.sql" -Encoding utf8
  $import=Start-Process "$MySqlBin/mysql.exe" -ArgumentList @('--no-defaults','--protocol=TCP','--host=127.0.0.1',"-P$Port",'-uroot','--default-character-set=utf8mb4') -RedirectStandardInput "$run/init.sql" -RedirectStandardOutput "$run/import.log" -RedirectStandardError "$run/import-error.log" -WindowStyle Hidden -Wait -PassThru
  if($import.ExitCode){throw 'Demo SQL import failed'}
  return [pscustomobject]@{Process=$process;Run=$run;Database=$database;Port=$Port;MySqlBin=$MySqlBin;Dsn="DRIVER={MySQL ODBC 8.0 Unicode Driver};SERVER=127.0.0.1;PORT=$Port;UID=root;DATABASE=$database;"}
 } catch {if($process -and -not $process.HasExited){Stop-Process -Id $process.Id};throw}
}
function Stop-LibraryDemoDatabase {
 param($Context)
 if($Context -and -not $Context.Process.HasExited){
  & "$($Context.MySqlBin)/mysqladmin.exe" --no-defaults --protocol=TCP --host=127.0.0.1 "-P$($Context.Port)" -uroot shutdown 2>$null | Out-Null
  if(-not $Context.Process.WaitForExit(10000)){Stop-Process -Id $Context.Process.Id}
 }
}
