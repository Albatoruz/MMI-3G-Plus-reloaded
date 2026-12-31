# Makes a FAT32 SD card a ready CarPlay test card: checks your two Apple identity files, copies the folder "card" and the two files
# to the top of the SD card and compares every file. Deletes nothing and sends nothing anywhere.
# -To FOLDER (instead of an SD card) and -Identity FOLDER are for tests on a PC.
param([string]$To = "", [string]$Identity = "", [switch]$NoIdentity)
$ErrorActionPreference = "Stop"; $src = Join-Path $PSScriptRoot "card"
function Stop-Here($t) { Write-Host ""; Write-Host "STOPPED, the card is not ready: $t" -ForegroundColor Red; exit 1 }
try {
    foreach ($n in "run.sh", "common.sh", "copie_scr.sh", "bin\cp-stack", "bin\cpdsp.bin") { if (-not (Test-Path -LiteralPath (Join-Path $src $n))) { Stop-Here "card\$n is missing. Unpack the whole zip first, then start this again" } }
    $own = @(); if (-not $NoIdentity) { $own = @("certificate.p7b", "identity.pk8") }
    if (-not $Identity) { $Identity = Join-Path $PSScriptRoot "identity" }
    foreach ($n in $own) {
        $p = Join-Path $Identity $n
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { Stop-Here "$n is missing. Put your own two files into the folder 'identity' first (none are included)" }
        $b = [IO.File]::ReadAllBytes($p)
        if ($b.Length -lt 40 -or $b.Length -gt 16384 -or $b[0] -ne 0x30) { Stop-Here "$n is not in the format the program reads (binary DER, not text)" }
    }
    if (-not $To) {
        $v = @(Get-Volume | Where-Object { $_.DriveLetter -and $_.DriveType -eq "Removable" -and $_.Size -gt 0 })
        if (-not $v) { Stop-Here "no SD card found. Put it into the PC and start this again" }
        Write-Host "SD cards and USB sticks in this PC:"
        foreach ($x in $v) { Write-Host ("  {0}:  {1}  {2:N1} GB  {3}" -f $x.DriveLetter, $x.FileSystemLabel, ($x.Size / 1GB), $x.FileSystem) }
        $a = (Read-Host "Letter of the card to use").Trim().TrimEnd("\", ":").ToUpper()
        $c = @($v | Where-Object { "$($_.DriveLetter)" -eq $a })
        if ($c.Count -ne 1) { Stop-Here "'$a' is not one of these cards" }
        if ($c[0].FileSystem -ne "FAT32") { Stop-Here "the card is $($c[0].FileSystem), the MMI needs FAT32. Format it as FAT32 yourself (this deletes what is on it)" }
        $To = "${a}:\"
    }
    if (-not (Test-Path -LiteralPath $To -PathType Container)) { Stop-Here "$To does not exist" }
    $same = { param($p, $q) (Get-FileHash -LiteralPath $p).Hash -eq (Get-FileHash -LiteralPath $q).Hash }
    # another project's card would be started instead of ours, or be broken by us
    $start = Join-Path $To "copie_scr.sh"
    if ((Test-Path -LiteralPath $start) -and -not (& $same (Join-Path $src "copie_scr.sh") $start)) { Stop-Here "this card already starts another program. Use an empty card" }
    $base = (Get-Item -LiteralPath $src).FullName.TrimEnd("\").Length + 1; $jobs = @()
    foreach ($f in Get-ChildItem -LiteralPath $src -Recurse -File) { $r = $f.FullName.Substring($base); if ($r -ne "copie_scr.sh") { $jobs += , @($f.FullName, $r) } }
    foreach ($n in $own) { $jobs += , @((Join-Path $Identity $n), "carplay\mfi\$n") }
    $jobs += , @((Join-Path $src "copie_scr.sh"), "copie_scr.sh")       # last: a half-made card must not start
    foreach ($j in $jobs) {
        $dst = Join-Path $To $j[1]; $dir = Split-Path $dst
        if (-not (Test-Path -LiteralPath $dir)) { [void](New-Item -ItemType Directory -Path $dir) }
        Copy-Item -LiteralPath $j[0] -Destination $dst -Force
        if (-not (& $same $j[0] $dst)) { Stop-Here "$($j[1]) was not copied correctly: try another card" }
    }
    Write-Host ""; Write-Host "DONE: $To is a CarPlay test card now ($($jobs.Count) files, compared). Eject it properly." -ForegroundColor Green
    if (-not $NoIdentity) { Write-Host "It holds your private Apple files: do not lend, share or upload the card. Next steps: README.txt" }; exit 0
} catch { Stop-Here $_.Exception.Message }
