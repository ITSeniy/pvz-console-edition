# Windows PowerShell 5.1's CreateFromDirectory writes backslashes into the
# central directory. Supply ZIP entry names explicitly on every runtime.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackageRoot,
    [Parameter(Mandatory)][string]$ArchivePath,
    [Parameter(Mandatory)][string[]]$Files
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Get-Item -LiteralPath $PackageRoot
$archive = [System.IO.Compression.ZipFile]::Open($ArchivePath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in $Files) {
        $relative = $file.Replace('\', '/')
        $entryName = $root.Name + '/' + $relative
        $source = Join-Path $root.FullName $relative
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $source, $entryName, [System.IO.Compression.CompressionLevel]::Optimal)
    }
} finally {
    $archive.Dispose()
}
