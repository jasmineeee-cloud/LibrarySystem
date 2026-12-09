param(
 [string]$QtRoot,
 [string]$CompilerRoot,
 [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
$resolvedTools=Resolve-LibraryToolchain -QtRoot $QtRoot -CompilerRoot $CompilerRoot
$QtRoot=$resolvedTools.QtRoot;$CompilerRoot=$resolvedTools.CompilerRoot

$repo=Split-Path $PSScriptRoot -Parent
if(-not $SkipBuild){& "$PSScriptRoot\build.ps1" -QtRoot $QtRoot -CompilerRoot $CompilerRoot}
$env:PATH="$QtRoot\bin;$CompilerRoot\bin;"+$env:PATH
$dist=Join-Path $repo 'dist'
New-Item -ItemType Directory -Path $dist -Force | Out-Null
$stage=Join-Path $dist ('stage-'+[guid]::NewGuid().ToString('N'))
$payload=Join-Path $stage 'LibrarySystem-Windows-x64'
New-Item -ItemType Directory -Path $payload -Force | Out-Null
Copy-Item "$repo\build-release\release\LibrarySystem.exe" $payload
& "$QtRoot\bin\windeployqt.exe" --release --compiler-runtime --no-translations "$payload\LibrarySystem.exe"
if($LASTEXITCODE -ne 0){throw 'Qt dependency deployment failed'}
Copy-Item "$repo\database" $payload -Recurse
Copy-Item "$repo\LICENSE" $payload
Copy-Item "$repo\THIRD_PARTY_NOTICES.md" $payload
$qtLicenseDir=Join-Path (Split-Path (Split-Path $QtRoot -Parent) -Parent) 'Licenses'
$dependencyLicenses=Join-Path $payload 'third-party-licenses'
if(-not (Test-Path -LiteralPath $qtLicenseDir)){throw "Qt license texts not found: $qtLicenseDir. Install the matching Qt license files before distributing."}
Copy-Item -LiteralPath $qtLicenseDir -Destination $dependencyLicenses -Recurse
Copy-Item "$repo\docs" $payload -Recurse
Copy-Item "$repo\README.md" "$payload\源码项目介绍.md"
Copy-Item "$repo\PACKAGING.md" "$payload\README.md"
Copy-Item "$repo\PACKAGING.md" "$payload\运行说明.md"
$runtimePath=$env:PATH
$env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
try {
$probe=Start-Process -FilePath "$payload\LibrarySystem.exe" -ArgumentList '--self-check' -RedirectStandardOutput "$stage\runtime-check.log" -RedirectStandardError "$stage\runtime-error.log" -WindowStyle Hidden -Wait -PassThru
} finally {$env:PATH=$runtimePath}
if($probe.ExitCode -ne 0){throw 'Runtime self-check failed'}
$version=Get-LibraryVersion
$zip=Join-Path $dist "LibrarySystem-$version-Windows-x64.zip"
Compress-Archive -LiteralPath $payload -DestinationPath $zip -Force
$hash=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $(Split-Path $zip -Leaf)" | Set-Content "$zip.sha256.txt" -Encoding ascii
Write-Output "Package: $zip"
Get-Content "$stage\runtime-check.log"
