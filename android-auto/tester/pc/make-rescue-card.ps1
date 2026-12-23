# Makes a FAT32 SD card a ready App connect rescue card: copies this folder to the top of the card and compares every file.
# Deletes nothing. The install card itself can be used: its own start files are kept in the folder install-card-old.
# -To FOLDER is only for tests on a PC.
param([string]$To = "")
$ErrorActionPreference = "Stop"; $src = $PSScriptRoot
function Stop-Here($t) { Write-Host ""; Write-Host "STOPPED, no rescue card made: $t" -ForegroundColor Red; exit 1 }
try {
    foreach ($n in "run.sh", "common.sh", "copie_scr.sh") { if (-not (Test-Path -LiteralPath (Join-Path $src $n))) { Stop-Here "$n is missing in this folder" } }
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
    $files = @("common.sh", "README.txt", "run.sh", "copie_scr.sh")
    if (Test-Path -LiteralPath (Join-Path $src "audi-backup\lsd.sh")) { $files = @("audi-backup\lsd.sh") + $files }
    else { Write-Host "Note: no copy of Audi's start file in this folder. The card then uses the copy on the MMI." }
    $same = { param($p, $q) (Get-FileHash -LiteralPath $p).Hash -eq (Get-FileHash -LiteralPath $q).Hash }
    foreach ($n in $files) {
        $from = Join-Path $src $n; $dst = Join-Path $To $n
        if ((Test-Path -LiteralPath $dst) -and -not (& $same $from $dst)) {
            $old = Join-Path $To "install-card-old"; if (-not (Test-Path -LiteralPath $old)) { [void](New-Item -ItemType Directory -Path $old) }
            $keep = Join-Path $old (Split-Path $n -Leaf); if (Test-Path -LiteralPath $keep) { $keep += "." + (Get-Date -Format "yyyyMMdd-HHmmss") }
            Copy-Item -LiteralPath $dst -Destination $keep; if (-not (& $same $dst $keep)) { Stop-Here "$n on the card could not be kept" }
        }
        $dir = Split-Path $dst; if (-not (Test-Path -LiteralPath $dir)) { [void](New-Item -ItemType Directory -Path $dir) }
        Copy-Item -LiteralPath $from -Destination $dst -Force
        if (-not (& $same $from $dst)) { Stop-Here "$n was not copied correctly: try another card" }
    }
    Write-Host ""; Write-Host "DONE: $To is a rescue card now. Eject it, label it RESCUE and keep it in the car." -ForegroundColor Green; exit 0
} catch { Stop-Here $_.Exception.Message }
