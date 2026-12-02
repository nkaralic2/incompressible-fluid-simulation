<#
.SYNOPSIS
  Pretvara adrese iz AMD uProf report.csv u imena funkcija.

.DESCRIPTION
  MinGW-ov fluid_sim.exe nema simbole koje uProf na Windowsu cita, pa report.csv
  sadrzi samo adrese (npr. fluid_sim.exe!0x14000cc1a). Ova skripta svaku adresu
  pripise najblizoj funkciji ispod nje (tablica simbola iz alata nm), saberi
  vrijeme po funkciji i ispise tabelu s postocima.

  Vazno: exe se ne smije ponovo graditi izmedju mjerenja i pokretanja skripte,
  jer se adrese odnose na tacno taj exe.

.EXAMPLE
  .\scripts\resolve-uprof.ps1 -Report C:\Temp\uprof-v0\report.csv -Exe .\build\fluid_sim.exe
#>
param(
    [Parameter(Mandatory = $true)] [string]$Report,
    [Parameter(Mandatory = $true)] [string]$Exe
)

if (-not (Get-Command nm -ErrorAction SilentlyContinue)) {
    $env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
}

$syms = nm -n -C $Exe | ForEach-Object {
    if ($_ -match '^([0-9a-fA-F]{16}) \w (.+)$') {
        [pscustomobject]@{ Addr = [Convert]::ToUInt64($Matches[1], 16); Name = $Matches[2] }
    }
}

$lines = Get-Content $Report

# Ukupno CPU vrijeme procesa (za postotke)
$total = $null
foreach ($line in $lines) {
    if ($line -match '\(PID:\d+\)",([0-9.]+)') {
        $total = [double]$Matches[1]
        break
    }
}

# Redovi tipa: "fluid_sim.exe!0x14000cc1a",0.0820,"...\fluid_sim.exe"
$rows = foreach ($line in $lines) {
    if ($line -match '^"[^"]*!0x([0-9a-fA-F]+)",([0-9.]+),') {
        $addr = [Convert]::ToUInt64($Matches[1], 16)
        $name = ($syms | Where-Object { $_.Addr -le $addr } | Select-Object -Last 1).Name
        [pscustomobject]@{ Function = $name; Seconds = [double]$Matches[2] }
    }
}

$summary = $rows | Group-Object Function | ForEach-Object {
    $sum = ($_.Group | Measure-Object Seconds -Sum).Sum
    [pscustomobject]@{
        Function = $_.Name
        Seconds  = [math]::Round($sum, 4)
        Percent  = if ($total) { [math]::Round(100.0 * $sum / $total, 1) } else { $null }
    }
} | Sort-Object Seconds -Descending

$summary | Format-Table -AutoSize

if ($total) {
    Write-Host ("Ukupno CPU vrijeme procesa: {0} s" -f $total)
}
Write-Host "Napomena: report.csv sadrzi samo 10 najvrucih adresa, pa su postoci donja granica."
