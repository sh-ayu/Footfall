$ErrorActionPreference = 'Stop'

$project = Split-Path -Parent $PSScriptRoot
$manifestPath = Join-Path $project 'manifest.json'
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$dll = Get-Item -LiteralPath (Join-Path $project "build/windows/x64/release/$($manifest.entry)")
$dist = Join-Path $project 'dist'
$zip = Join-Path $dist 'Footfall-client-windows-x64.zip'

New-Item -Path $dist -ItemType Directory -Force | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
$output = [System.IO.File]::Create($zip)
try {
    $archive = [System.IO.Compression.ZipArchive]::new($output, 'Create', $true)
    try {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $dll.FullName, "$($manifest.name)/$($manifest.entry)"
        ) | Out-Null
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $manifestPath, "$($manifest.name)/manifest.json"
        ) | Out-Null
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, (Join-Path $project 'LICENSE'), "$($manifest.name)/LICENSE"
        ) | Out-Null
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, (Join-Path $project 'THIRD_PARTY_NOTICES.md'), "$($manifest.name)/THIRD_PARTY_NOTICES.md"
        ) | Out-Null
        $packs = Join-Path $project 'resource_packs'
        foreach ($file in Get-ChildItem -LiteralPath $packs -File -Recurse) {
            $relative = [System.IO.Path]::GetRelativePath($packs, $file.FullName).Replace([char]92, [char]47)
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, $file.FullName, "$($manifest.name)/resource_packs/$relative"
            ) | Out-Null
        }
        foreach ($license in Get-ChildItem -LiteralPath (Join-Path $project 'licenses') -File) {
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, $license.FullName, "$($manifest.name)/licenses/$($license.Name)"
            ) | Out-Null
        }
    } finally {
        $archive.Dispose()
    }
} finally {
    $output.Dispose()
}

$hash = Get-FileHash -LiteralPath $zip -Algorithm SHA256
"$($hash.Hash.ToLowerInvariant())  $([System.IO.Path]::GetFileName($zip))" |
    Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ascii
Write-Output $zip
