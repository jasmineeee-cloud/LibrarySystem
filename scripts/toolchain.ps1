# Shared discovery. Explicit parameters > environment > tools.local.json > PATH > common layouts.
function Resolve-LibraryDirectory {
    param([string]$Explicit, [string]$EnvironmentName, [string]$ConfigName, [string]$CommandName, [string[]]$Candidates, [string]$RequiredFile)
    $configFile=Join-Path (Split-Path $PSScriptRoot -Parent) 'tools.local.json'
    $configured=$null
    if(Test-Path -LiteralPath $configFile){$configured=(Get-Content -LiteralPath $configFile -Raw -Encoding UTF8 | ConvertFrom-Json).$ConfigName}
    $preferred=if($Explicit){$Explicit}elseif([Environment]::GetEnvironmentVariable($EnvironmentName)){[Environment]::GetEnvironmentVariable($EnvironmentName)}else{$configured}
    if($preferred){
        if(-not (Test-Path -LiteralPath (Join-Path $preferred $RequiredFile))){throw "Invalid $ConfigName '$preferred'; missing $RequiredFile. See tools.example.json."}
        return [IO.Path]::GetFullPath($preferred)
    }
    $command=Get-Command $CommandName -ErrorAction SilentlyContinue | Select-Object -First 1
    if($command){
        $found=Split-Path $command.Source -Parent
        if($RequiredFile.StartsWith('bin/')){$found=Split-Path $found -Parent}
        if(Test-Path -LiteralPath (Join-Path $found $RequiredFile)){return $found}
    }
    foreach($candidate in $Candidates){if($candidate -and (Test-Path -LiteralPath (Join-Path $candidate $RequiredFile))){return [IO.Path]::GetFullPath($candidate)}}
    throw "Cannot find $ConfigName. Set $EnvironmentName or copy tools.example.json to tools.local.json and enter your installation path."
}
function Resolve-LibraryToolchain {
    param([string]$QtRoot,[string]$CompilerRoot,[string]$MySqlBin,[switch]$NeedMySql)
    $qtCandidates=@();$compilerCandidates=@()
    foreach($base in @('C:/Qt','D:/Qt','D:/qtinstaller')){
        if(Test-Path -LiteralPath $base){
            $qtCandidates+=@(Get-ChildItem -LiteralPath $base -Directory | Sort-Object Name -Descending | ForEach-Object {Join-Path $_.FullName 'mingw_64'})
            $tools=Join-Path $base 'Tools'
            if(Test-Path -LiteralPath $tools){$compilerCandidates+=@(Get-ChildItem -LiteralPath $tools -Directory -Filter 'mingw*' | Sort-Object Name -Descending | ForEach-Object {$_.FullName})}
        }
    }
    $qt=Resolve-LibraryDirectory -Explicit $QtRoot -EnvironmentName 'LIBRARY_QT_ROOT' -ConfigName 'QtRoot' -CommandName 'qmake.exe' -Candidates $qtCandidates -RequiredFile 'bin/qmake.exe'
    $compiler=Resolve-LibraryDirectory -Explicit $CompilerRoot -EnvironmentName 'LIBRARY_COMPILER_ROOT' -ConfigName 'CompilerRoot' -CommandName 'mingw32-make.exe' -Candidates $compilerCandidates -RequiredFile 'bin/mingw32-make.exe'
    if(-not (Test-Path -LiteralPath (Join-Path $compiler 'bin/g++.exe'))){throw 'MinGW g++ is missing.'}
    $mysql=$null
    if($NeedMySql){
        $mysqlCandidates=@()
        if(Test-Path -LiteralPath 'C:/Program Files/MySQL'){$mysqlCandidates=@(Get-ChildItem -LiteralPath 'C:/Program Files/MySQL' -Directory -Filter 'MySQL Server*' | Sort-Object Name -Descending | ForEach-Object {Join-Path $_.FullName 'bin'})}
        $mysql=Resolve-LibraryDirectory -Explicit $MySqlBin -EnvironmentName 'LIBRARY_MYSQL_BIN' -ConfigName 'MySqlBin' -CommandName 'mysqld.exe' -Candidates $mysqlCandidates -RequiredFile 'mysqld.exe'
        foreach($file in @('mysql.exe','mysqladmin.exe')){if(-not (Test-Path -LiteralPath (Join-Path $mysql $file))){throw "MySQL tool is missing: $file"}}
    }
    return [pscustomobject]@{QtRoot=$qt;CompilerRoot=$compiler;MySqlBin=$mysql}
}
function Get-LibraryVersion {
    $pro=Get-Content (Join-Path (Split-Path $PSScriptRoot -Parent) 'LibrarySystem.pro') -Raw -Encoding UTF8
    $version=[regex]::Match($pro,'(?m)^VERSION\s*=\s*(\d+\.\d+\.\d+)\s*$').Groups[1].Value
    if(-not $version){throw 'Cannot read VERSION from LibrarySystem.pro'}
    return $version
}
