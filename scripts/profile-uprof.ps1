param(
    [Parameter(Mandatory)][string]$Exe,
    [ValidatePattern('^[A-Za-z0-9._-]+$')][string]$Version = 'openmp-simd',
    [ValidateRange(1, 100)][int]$Repeats = 10,
    [ValidateRange(1, 256)][int]$Threads = 4,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$Profiler = 'C:/Program Files/AMD/AMDuProf/bin/AMDuProfCLI.exe',
    [string]$ToolchainBin = 'C:/msys64/ucrt64/bin'
)

$ErrorActionPreference = 'Stop'
$binary = (Resolve-Path -LiteralPath $Exe).Path
$folder = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$target = Join-Path $folder 'fluid_sim.exe'
$capture = Join-Path $folder 'capture'
$report = Join-Path $folder 'uprof-report.csv'
$culture = [Globalization.CultureInfo]::InvariantCulture

foreach ($tool in @($profiler, "$ToolchainBin/strip.exe", "$ToolchainBin/nm.exe", "$ToolchainBin/objcopy.exe")) {
    if (!(Test-Path -LiteralPath $tool -PathType Leaf)) {
        throw "Nedostaje alat $tool"
    }
}

$originalPath = $env:Path
$originalThreads = $env:OMP_NUM_THREADS
$originalDynamic = $env:OMP_DYNAMIC
$env:OMP_NUM_THREADS = [string]$Threads
$env:OMP_DYNAMIC = 'FALSE'
$env:Path = "$ToolchainBin;$originalPath"
Push-Location -LiteralPath $folder
try {
    & "$ToolchainBin/strip.exe" --strip-all -o $target $binary
    if ($LASTEXITCODE -ne 0) { throw 'Priprema kopije za uProf nije uspjela.' }

    # Verify that stripping the GNU symbols leaves the instructions unchanged.
    & "$ToolchainBin/objcopy.exe" -O binary --only-section=.text $binary original.text
    if ($LASTEXITCODE -ne 0) { throw 'Nije moguće provjeriti .text izvornog builda.' }
    & "$ToolchainBin/objcopy.exe" -O binary --only-section=.text $target snimljena-kopija.text
    if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath snimljena-kopija.text).Hash -ne
                              (Get-FileHash -LiteralPath original.text).Hash) {
        throw 'Mašinski kod kopije razlikuje se od izvornog builda.'
    }

    & $profiler collect --config hotspots -o $capture $target --reference --version $Version --repeats $Repeats
    if ($LASTEXITCODE -ne 0) { throw 'UProf prikupljanje uzoraka nije uspjelo.' }

    $results = Import-Csv -LiteralPath 'benchmarks/reference.csv'
    if ([int]$results.broj_niti -ne $Threads -or $results.mreza -ne '128x128') {
        throw 'Profil nije izvršio očekivani referentni slučaj.'
    }

    & $profiler report -i $capture --detail --cutoff 1000 --report-output $report
    if ($LASTEXITCODE -ne 0) { throw 'UProf nije izvezao izvještaj.' }

    # The Windows report may list addresses even when the original MinGW build has symbols.
    $symbols = @(& "$ToolchainBin/nm.exe" -n -C --defined-only $binary | ForEach-Object {
        if ($_ -match '^([0-9A-Fa-f]+) [tT] (.+)$') {
            [pscustomobject]@{ Address = [Convert]::ToUInt64($Matches[1], 16); Name = $Matches[2] }
        }
    })
    if ($LASTEXITCODE -ne 0 -or !$symbols.Count) { throw 'U originalnom exe fajlu nema čitljivih simbola.' }

    $functionTable = $false
    $total = 0.0
    $samples = @(foreach ($line in Get-Content -LiteralPath $report) {
        if ($line -match '^"\d+ HOTTEST FUNCTIONS') {
            $functionTable = $true
        } elseif ($line -match '^"\d+ HOTTEST PROCESSES') {
            $functionTable = $false
        } elseif ($functionTable -and $line -match '^"fluid_sim\.exe!0x([0-9a-fA-F]+)",([0-9.]+),') {
            [pscustomobject]@{
                Address = [Convert]::ToUInt64($Matches[1], 16)
                Seconds = [double]::Parse($Matches[2], $culture)
            }
        } elseif (!$total -and $line -match 'fluid_sim\.exe \(PID:\d+\)",([0-9.]+)') {
            $total = [double]::Parse($Matches[1], $culture)
        }
    })
    if (!$samples.Count -or $total -le 0) { throw 'UProf izvještaj nema uzorke simulatora.' }

    $functionTimes = @{}
    $index = 0
    foreach ($sample in ($samples | Sort-Object Address)) {
        while ($index + 1 -lt $symbols.Count -and $symbols[$index + 1].Address -le $sample.Address) {
            $index++
        }
        if ($symbols[$index].Address -gt $sample.Address) { continue }
        $functionTimes[$symbols[$index].Name] += $sample.Seconds
    }
    $summary = $functionTimes.GetEnumerator() | ForEach-Object {
        [pscustomobject]@{
            Funkcija = $_.Key
            CPU_sekunde = [math]::Round($_.Value, 4)
            Udio_procesa_pct = [math]::Round(100 * $_.Value / $total, 2)
        }
    } | Sort-Object CPU_sekunde -Descending
    $summary | Export-Csv -LiteralPath (Join-Path $folder 'hotspots-po-funkcijama.csv') -NoTypeInformation -Encoding utf8
    $summary | Select-Object -First 10 | Format-Table -Property CPU_sekunde,Udio_procesa_pct,Funkcija -Wrap
    Write-Output "Rezultati su u $folder"
} finally {
    Pop-Location
    $env:Path = $originalPath
    $env:OMP_NUM_THREADS = $originalThreads
    $env:OMP_DYNAMIC = $originalDynamic
}
