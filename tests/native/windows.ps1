# SPDX-License-Identifier: GPL-3.0-or-later
param([ValidateSet('ntfs','exfat','fat32')][string]$Id,
      [ValidateSet('provider','native')][string]$Origin,
      [ValidateSet('write','verify')][string]$Phase)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module Storage -ErrorAction Stop
[Environment]::OSVersion.VersionString
$format = @{ntfs='NTFS';exfat='exFAT';fat32='FAT32'}[$Id]
Set-Location media
$image = if ($Phase -eq 'write') { "$Origin.img" } else { "$Origin-back.img" }
$size = (Get-Item -LiteralPath $image).Length
if ($size -le 0 -or $size % 512 -ne 0) { throw 'Invalid geometry' }
# A private empty VHD with a single MBR partition. Only its payload crosses
# the interface, without introducing a partition table into the filesystem.
$vhd = Join-Path $env:RUNNER_TEMP ("qa-" + [guid]::NewGuid() + '.vhd')
$offset = 1MB
$raw = "$vhd.raw"
$diskStream = [IO.File]::Open($raw, 'CreateNew', 'Write', 'None')
try {
    $mbr = [byte[]]::new(512)
    [guid]::NewGuid().ToByteArray()[0..3].CopyTo($mbr,440)
    $mbr[450] = if ($Id -eq 'fat32') { 12 } else { 7 }
    [BitConverter]::GetBytes([uint32]($offset/512)).CopyTo($mbr,454)
    [BitConverter]::GetBytes([uint32]($size/512)).CopyTo($mbr,458)
    $mbr[510] = 85
    $mbr[511] = 170
    $diskStream.Write($mbr,0,512)
    $diskStream.Position = $offset
    $src = [IO.File]::OpenRead((Resolve-Path $image).Path)
    try { $src.CopyTo($diskStream) } finally { $src.Dispose() }
    $diskStream.SetLength($offset+$size+1MB)
} finally { $diskStream.Dispose() }
# Convert-VHD is not present on all Windows images. Build a fixed VHD with
# the existing Python interpreter and a standards-compliant footer.
python ..\tests\native\vhd.py $raw $vhd
if ($LASTEXITCODE) { throw 'VHD creation failed' }
function Compare-Payload([string]$name,[string]$dest) {
    if ((Get-FileHash -LiteralPath $name).Hash -ne (Get-FileHash -LiteralPath $dest).Hash) { throw "Data mismatch in $dest" }
}
function Invoke-VolumePass([int]$pass) {
    $mounted = Mount-DiskImage -ImagePath $vhd -StorageType VHD -NoDriveLetter -PassThru
    try {
        $disk = $mounted | Get-Disk
        if ($null -eq $disk -or @($disk).Count -ne 1 -or $disk.IsBoot -or $disk.IsSystem -or
            $disk.Size -ne $offset+$size+1MB -or $disk.BusType -notin @('File Backed Virtual','Virtual')) {
            throw 'Unexpected disk identity'
        }
        if ($disk.IsOffline) { $disk | Set-Disk -IsOffline $false }
        $p = Get-Partition -DiskNumber $disk.Number -PartitionNumber 1
        if ($p.Size -ne $size -or $p.Offset -ne $offset -or $p.IsBoot -or $p.IsSystem) { throw 'Unexpected partition' }
        if ($Origin -eq 'native' -and $Phase -eq 'write' -and $pass -eq 0) {
            Format-Volume -Partition $p -FileSystem $format -NewFileSystemLabel QA -Confirm:$false -Force | Out-Host
        }
        if (!$p.DriveLetter -or [int]$p.DriveLetter -eq 0) {
            $p | Add-PartitionAccessPath -AssignDriveLetter
            $p = Get-Partition -DiskNumber $disk.Number -PartitionNumber 1
        }
        $volume = $p | Get-Volume
        if ($volume.FileSystemType -ne $format -or [int]$p.DriveLetter -eq 0) { throw "Native mount failed for $format" }
        $root = "$($p.DriveLetter):\"
        Write-Output "$Phase pass=$pass format=$format size=$size origin=$Origin"
        if ($Phase -eq 'write') {
            if ($pass -eq 0) {
                if ($Origin -eq 'provider') { Compare-Payload proof.bin "${root}PROOF.BIN" }
                else { Copy-Item proof.bin "${root}PROOF.BIN" }
                Copy-Item replacement.bin "${root}PROOF.BIN" -Force
                Copy-Item keep.bin "${root}KEEP.BIN"
            }
            Compare-Payload replacement.bin "${root}PROOF.BIN"
        } else {
            Compare-Payload driver.bin "${root}PROOF.BIN"
            if ($pass -eq 0) {
                Compare-Payload created.bin "${root}NEW.BIN"
                Remove-Item -LiteralPath "${root}NEW.BIN"
            } elseif (Test-Path -LiteralPath "${root}NEW.BIN") { throw 'Deletion failed' }
        }
        Compare-Payload keep.bin "${root}KEEP.BIN"
    } finally { Dismount-DiskImage -ImagePath $vhd }
}
Invoke-VolumePass 0
Invoke-VolumePass 1
if ($Phase -eq 'write') {
    $file = [IO.File]::OpenRead($vhd)
    try {
        $file.Position = $offset
        $dest = [IO.File]::Open((Resolve-Path $image).Path, 'Truncate','Write','None')
        try { $file.CopyTo($dest); $dest.SetLength($size) } finally { $dest.Dispose() }
    } finally { $file.Dispose() }
}
Write-Output "WINDOWS_PASS $Id $Origin $Phase"
