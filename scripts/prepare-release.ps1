param([string]$QtRoot,[string]$CompilerRoot,[switch]$SkipBuild)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/toolchain.ps1"
$repo=Split-Path $PSScriptRoot -Parent
$version=Get-LibraryVersion
& "$PSScriptRoot/package.ps1" -QtRoot $QtRoot -CompilerRoot $CompilerRoot -SkipBuild:$SkipBuild
$dist=Join-Path $repo 'dist'
$release=Join-Path $dist "release/v$version"
New-Item -ItemType Directory -Path $release -Force | Out-Null
$binary=Join-Path $dist "LibrarySystem-$version-Windows-x64.zip"
Copy-Item -LiteralPath $binary -Destination $release -Force
Copy-Item -LiteralPath "$binary.sha256.txt" -Destination $release -Force
$notes=Join-Path $repo "docs/releases/v$version.md"
if(-not (Test-Path -LiteralPath $notes)){throw "Missing release notes: $notes"}
Copy-Item -LiteralPath $notes -Destination (Join-Path $release 'RELEASE_NOTES.md') -Force
Push-Location $repo
$previousGitLocks=$env:GIT_OPTIONAL_LOCKS
try {
    $env:GIT_OPTIONAL_LOCKS='0'
    $paths=@(& git -c core.quotepath=false ls-files --cached --others --exclude-standard)
    if($LASTEXITCODE -ne 0){throw 'git ls-files failed'}
    $source=Join-Path $release "LibrarySystem-$version-Source-GBK.zip"
    Add-Type -AssemblyName System.IO.Compression
    $stream=[IO.File]::Open($source,[IO.FileMode]::Create)
    $archive=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach($relative in ($paths | Sort-Object -Unique)){
            if($relative -match '^(\.git|build[^/]*|dist|test-runs|work|outputs)/' -or $relative -match '(^|/)(tools\.local\.json|connection\.ini|\.env)$'){continue}
            $absolute=[IO.Path]::GetFullPath((Join-Path $repo $relative))
            if(-not $absolute.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid source path'}
            if(-not (Test-Path -LiteralPath $absolute -PathType Leaf)){continue}
            $entry=$archive.CreateEntry("LibrarySystem/$relative",[IO.Compression.CompressionLevel]::Optimal)
            $entryStream=$entry.Open();$inputStream=[IO.File]::OpenRead($absolute)
            try {$inputStream.CopyTo($entryStream)} finally {$inputStream.Dispose();$entryStream.Dispose()}
        }
    } finally {$archive.Dispose();$stream.Dispose()}
    $sourceHash=(Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
    "$sourceHash  $(Split-Path $source -Leaf)" | Set-Content "$source.sha256.txt" -Encoding ascii
    $commit=(& git rev-parse HEAD).Trim()
    $dirty=@(& git status --porcelain).Count -gt 0
    [ordered]@{version=$version;base_commit=$commit;working_tree_has_changes=$dirty;source='working tree snapshot; commit and push these changes before tagging';assets=@((Split-Path $binary -Leaf),(Split-Path $source -Leaf))} | ConvertTo-Json | Set-Content (Join-Path $release 'release-manifest.json') -Encoding UTF8
} finally {Pop-Location;$env:GIT_OPTIONAL_LOCKS=$previousGitLocks}
Write-Output "Prepared release files: $release"
Write-Output 'No commit, tag, push, or GitHub Release was created. See docs/RELEASING.md.'
