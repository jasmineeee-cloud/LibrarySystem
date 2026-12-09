# CI only: download dependencies into RUNNER_TEMP, never a personal MySQL install.
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or -not $env:RUNNER_TEMP){throw 'Run this provisioner only on GitHub hosted Windows CI.'}
$root=Join-Path $env:RUNNER_TEMP 'library-ci-mysql'
New-Item -ItemType Directory -Path $root -Force | Out-Null
$server=Join-Path $root 'mysql.zip'
$driver=Join-Path $root 'odbc.msi'
Invoke-WebRequest 'https://cdn.mysql.com/archives/mysql-8.0/mysql-8.0.43-winx64.zip' -OutFile $server -TimeoutSec 240
Invoke-WebRequest 'https://cdn.mysql.com/archives/mysql-connector-odbc-8.0/mysql-connector-odbc-8.0.33-winx64.msi' -OutFile $driver -TimeoutSec 120
Expand-Archive -LiteralPath $server -DestinationPath $root -Force
$install=Start-Process msiexec.exe -ArgumentList @('/i',"`"$driver`"",'/qn','/norestart','/l*v',"`"$root/odbc-install.log`"") -WindowStyle Hidden -Wait -PassThru
if($install.ExitCode -notin @(0,3010)){throw "ODBC install failed: $($install.ExitCode)"}
$bin=Join-Path $root 'mysql-8.0.43-winx64/bin'
if(-not (Test-Path -LiteralPath "$bin/mysqld.exe")){throw 'MySQL extraction failed'}
"LIBRARY_MYSQL_BIN=$bin" | Out-File $env:GITHUB_ENV -Encoding utf8 -Append
