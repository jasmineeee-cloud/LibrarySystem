param([string]$QtRoot,[string]$CompilerRoot,[string]$MySqlBin,[switch]$Database)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
$failures=0
function Report([bool]$Ok,[string]$Message){
    if($Ok){Write-Output "PASS $Message"}else{Write-Output "FAIL $Message";$script:failures++}
}
Report ([Environment]::Is64BitProcess) 'Run with 64-bit PowerShell on 64-bit Windows'
try {
    $python=Get-Command python -ErrorAction Stop
    & $python.Source -c 'import sys; assert sys.version_info >= (3,9); print("Python",sys.version.split()[0])'
    Report ($LASTEXITCODE -eq 0) 'Python 3.9 or newer'
} catch {Report $false 'Python not found. Install Python and enable its PATH option.'}
try {
    $tools=Resolve-LibraryToolchain -QtRoot $QtRoot -CompilerRoot $CompilerRoot -MySqlBin $MySqlBin -NeedMySql:$Database
    Write-Output ($tools | Format-List | Out-String)
    $version=& "$($tools.QtRoot)/bin/qmake.exe" -query QT_VERSION
    Report ($LASTEXITCODE -eq 0 -and $version.StartsWith('6.')) "Qt 6 detected: $version"
    foreach($module in @('QtWidgets','QtSql','QtNetwork','QtConcurrent','QtPrintSupport','QtTest')){Report (Test-Path -LiteralPath "$($tools.QtRoot)/include/$module") "Qt module $module"}
    Report (Test-Path -LiteralPath "$($tools.QtRoot)/plugins/sqldrivers/qsqlodbc.dll") 'Qt QODBC plugin'
    if($Database){
        & "$($tools.MySqlBin)/mysqld.exe" --version
        $drivers=@(Get-OdbcDriver -Platform '64-bit' -Name 'MySQL ODBC 8.0 Unicode Driver' -ErrorAction SilentlyContinue)
        Report ($drivers.Count -gt 0) '64-bit MySQL ODBC 8.0 Unicode Driver (required by isolated test scripts)'
        Write-Output 'Database checks do not connect to, create, or change any database.'
    }
} catch {Report $false $_.Exception.Message}
if($failures){throw "$failures environment check(s) failed. See docs/GETTING_STARTED.md."}
Write-Output 'Environment check passed. This does not prove an existing DSN can connect.'
