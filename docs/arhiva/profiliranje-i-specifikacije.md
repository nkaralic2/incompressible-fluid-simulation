# Profiliranje i specifikacije računara

> Historijski zapis. Aktuelni postupak i rezultati su u [dokumentaciji projekta](../README.md).

Dan 1, Osoba A. Cilj: svako na timu može profilirati `fluid_sim.exe` istim postupkom, a specifikacije računara idu u izvještaj.

## 1. Uputstvo za profiliranje (AMD uProf)

Vrijedi za AMD Ryzen računare. Na Intel procesoru koristiti Intel VTune (isti koraci, drugi alat).

### Korak 1: Instalacija
1. Preuzeti AMD uProf za Windows sa stranice https://www.amd.com/en/developer/uprof.html (na stranici je trenutno verzija 6.0, Windows instalacija `AMDuProf-6.0.1520.exe`, oko 115 MB; komande u ovom uputstvu provjerene su po dokumentaciji starije verzije 5.x, pa ako neka opcija ne postoji, `AMDuProfCLI.exe --help` ispiše tačnu sintaksu).
2. Pokrenuti instalaciju s administratorskim pravima i prihvatiti zadane opcije.
3. Alat se instalira u `C:\Program Files\AMD\AMDuProf`. Komandna linija je `C:\Program Files\AMD\AMDuProf\bin\AMDuProfCLI.exe`.

### Korak 2: Izgraditi projekat u RelWithDebInfo
Ovaj build ima optimizacije (`-O2`), debug simbole (`-g`) i `-fno-omit-frame-pointer`, pa profiler može povezati uzorke s funkcijama i rekonstruisati call stack.

```powershell
$env:Path = "C:/msys64/ucrt64/bin;C:/msys64/usr/bin;C:/Program Files/CMake/bin;" + $env:Path

cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER="C:/msys64/ucrt64/bin/g++.exe" `
  -DCMAKE_MAKE_PROGRAM="C:/msys64/ucrt64/bin/mingw32-make.exe" `
  -DCMAKE_PREFIX_PATH="C:/msys64/ucrt64"

cmake --build build --parallel 2
```

`RelWithDebInfo` je zadani build (nije potrebno zadavati `-DCMAKE_BUILD_TYPE`). U ispisu konfiguracije treba pisati `Build type: RelWithDebInfo`.

### Korak 3: Pripremiti računar za mjerenje
- Laptop mora biti na punjaču, a Windows power mode na "Best performance".
- Zatvoriti sve programe (browser, VS Code), a ako je projekat u OneDrive folderu, pauzirati sinhronizaciju.
- Ne pokretati ništa drugo dok traje mjerenje.

### Korak 4: Prikupiti profil (CLI)
Time-based profil nad referentnim benchmarkom (200 koraka, fiksni seed). Svaka sesija ide u novi folder:

```powershell
& "C:\Program Files\AMD\AMDuProf\bin\AMDuProfCLI.exe" collect --config tbp `
  -o C:\Temp\uprof-v0 `
  .\build\fluid_sim.exe --reference --version v0-naive --repeats 5
```

Napomene (provjereno na uProf 6.0.1520, AMD Ryzen 5 5500H):
- `tbp` je time-based sampling. Ispisuje upozorenje da će ga u budućim verzijama zamijeniti `hotspots` (to znači i call stack); `hotspots` s opcijom `-g` radi na RelWithDebInfo buildu (vidi korak 5b).
- Windows 11 često radi iznad Hyper-V-a, pa u izvještaju piše `Virtual Machine: Yes`. Mjeri se `CPU_TIME` (gdje se troši vrijeme). Hardverske brojače (`cpi`, `branch`, `assess`) ne koristiti dok se ne provjeri da rade.
- Ako se pojavi greška o dozvolama ili driveru, pokrenuti PowerShell kao Administrator.
- GUI alternativa: AMD uProf, CPU profiling (Time-based), putanja do `fluid_sim.exe` i argumenti `--reference --version v0-naive --repeats 5`.

### Korak 5: Izvještaj i imena funkcija
Izvještaj iz sesije (stvara `report.csv` u folderu sesije):

```powershell
& "C:\Program Files\AMD\AMDuProf\bin\AMDuProfCLI.exe" report -i C:\Temp\uprof-v0
```

Sekcija `10 HOTTEST FUNCTIONS` u `report.csv` za `RelWithDebInfo` build (s `-g`) već sadrži imena funkcija, pa skripta nije potrebna (provjereno 2.12.2026). Za build bez `-g` (npr. Release) uProf prikazuje samo adrese (`fluid_sim.exe!0x14000cc1a`). Tada se imena dobiju skriptom `scripts/resolve-uprof.ps1`. Ako PowerShell odbije skriptu (execution policy), prije pokretanja upisati `Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass`:

```powershell
.\scripts\resolve-uprof.ps1 -Report C:\Temp\uprof-v0\report.csv -Exe .\build\fluid_sim.exe
```

Pravila:
- Između mjerenja i pokretanja skripte **ne graditi ponovo** `fluid_sim.exe`, jer se adrese odnose na tačno taj fajl.
- Skripta pripisuje adresu najbližoj funkciji ispod nje, a funkcije koje je kompajler ugradio u druge broje se pod funkciju koja ih sadrži.
- `report.csv` sadrži samo 10 najvrućih adresa ili funkcija. Za adrese su postoci iz skripte donja granica, a za imena funkcija udio se računa od ukupnog CPU vremena procesa (sekcija `10 HOTTEST PROCESSES`).
- Prvih 5 funkcija s vremenom upisati u tabelu rezultata (`02-Tabela-rezultata.md`).

Primjer iz probnog mjerenja (Release build, 128x128, 200 koraka): 9 od 10 najvrućih adresa pripada funkciji `PressureSolver::solve`, a preostala `FLIPSimulator::extrapolateVelocities`. Rezultat pravog mjerenja na `RelWithDebInfo` buildu je u odjeljku 3.

### Korak 5b (opcionalno): call stack (ko koga poziva)

`collect --config hotspots` sam ne sprema lanac poziva. Treba dodati `-g` pri **prikupljanju** (na Windowsu to znači frame pointer, a build ima `-fno-omit-frame-pointer`), a pri izvještaju `--detail -g`:

```powershell
& "C:\Program Files\AMD\AMDuProf\bin\AMDuProfCLI.exe" collect --config hotspots -g `
  -o C:\Temp\uprof-v0-cs `
  .\build\fluid_sim.exe --reference --version v0-naive --repeats 5

& "C:\Program Files\AMD\AMDuProf\bin\AMDuProfCLI.exe" report -i C:\Temp\uprof-v0-cs --detail -g --cutoff 20 --report-output C:\Temp\uprof-v0-cs\report-callstack.csv
```

Ako se `-g` doda samo pri `report`, ispiše se `WARNING: Ignoring (-g) option as call-stack data is not collected`. U `report-callstack.csv` su sekcije `FUNCTION TABLE` (self i inclusive vrijeme) i `CALLGRAPH` (pozivatelji i pozvane funkcije). Pokretanje benchmarka pod profilerom dopisuje red u `benchmarks/reference.csv`, pa taj red ne zadržavati (vratiti službeni CSV).

### Korak 6: Sačuvati dokaz
Dokazi za početni profil R1 nalaze se u [folderu uProf izvoza](../../profiles/R1/v0-naive/).

### Rezerva: gprof ne radi na ovoj postavci
Probano na R1 (MinGW g++ 16.2.0, Windows 11): build s `-pg` (`-DCMAKE_CXX_FLAGS="-pg" -DCMAKE_EXE_LINKER_FLAGS="-pg"`) se izgradi i program se normalno izvrši, ali `gprof` ispiše prazan "Flat profile" (zaglavlje tabele bez ijednog reda). Zato gprof ne koristiti, a rezerve su ovim redom:

1. **Glavna metoda:** uProf (koraci 4 i 5); `scripts/resolve-uprof.ps1` samo ako report prikazuje adrese.
2. **Ako uProf ne radi na nekom računaru:** ugrađeno mjerenje po fazama. Komanda `.\build\fluid_sim.exe --nx 128 --ny 128 --steps 200 --timed` ispiše vrijeme i postotak za svaku fazu (P2G, gravitacija, pritisak, G2P, advekcija). Ona upisuje u `benchmarks/bench_custom.csv` i `benchmarks/benchmark_summary.csv`, pa te izmjene ne commitati. Provjeriti da `runBenchmarked` u `main.cpp` poziva `sim.extrapolateVelocities();` između `updateCellTypes()` i `savePreviousVelocities()`.
3. **Na Intel računaru:** Intel VTune umjesto uProf-a.

Opcija `-DUSE_GPROF=ON` ostaje u `CMakeLists.txt`, ali na R1 ne daje podatke.

## 2. Specifikacije računara

Na svakom računaru na kojem se pokreće simulacija pokrenuti u PowerShellu:

```powershell
Get-CimInstance Win32_Processor | Select-Object Name, NumberOfCores, NumberOfLogicalProcessors, MaxClockSpeed
"{0:N1} GB RAM" -f ((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version
Get-CimInstance Win32_VideoController | Select-Object Name
g++ --version
cmake --version
```

Zatim popuniti red u tabeli (jedan red po računaru):

| Oznaka | Vlasnik | CPU model | Jezgara / niti | Maks. takt (MHz) | RAM (GB) | OS | Kompajler | Power mode |
|---|---|---|---|---|---|---|---|---|
| R1 | Emira | AMD Ryzen 5 5500H with Radeon Graphics | 4 / 8 | 3301 (prijavljeni takt) | 13.9 | Windows 11 Home Single Language (10.0.26200) | GNU g++ 16.2.0 (MSYS2 UCRT64) | Best performance |
| R2 | Osoba B, Dan 4 | AMD Ryzen 5 3500U with Radeon Vega Mobile Gfx | 4 / 8 | 2100 (prijavljeni takt) | 9.9 | Windows 10 Pro (10.0.19045) | GNU g++ 16.2.0 (MSYS2 UCRT64) | Balanced, na punjaču |
| R3 | | | | | | | | |
| R4 | | | | | | | | |

Svaka brojka iz benchmarka u tabeli rezultata mora imati oznaku računara (R1 do R4), jer se brojke s različitih računara ne smiju direktno poredati.

## 3. Zapisnik provjere na R1 (Dan 1, 29.11.2026)

Ovdje je zabilježeno šta je Osoba A stvarno provjerila i šta je ostalo za kasnije.

### Šta je provjereno i radi

| Stavka | Rezultat |
|---|---|
| Računar | R1: AMD Ryzen 5 5500H, 4 jezgre / 8 niti, Windows 11 |
| Instalacija | AMD uProf 6.0.1520.0 (`AMDuProfCLI.exe --version`) |
| Prikupljanje | `collect --config tbp` nad `fluid_sim.exe --nx 128 --ny 128 --steps 200 --no-output` (Release build): profil trajao 2.04 s, uProf ispisao upozorenje da će `tbp` zamijeniti `hotspots` |
| Izvještaj | `report -i C:\Temp\uprof-test` napravio `report.csv` |
| Obuhvat | 0.918 od 0.922 s CPU vremena je u `fluid_sim.exe` |
| Okruženje | izvještaj prijavljuje `Virtual Machine: Yes (Microsoft Hyper-V)`; mjeri se samo `CPU_TIME` |
| Simbolika | uProf prikazuje samo adrese, imena se dobijaju skriptom `scripts/resolve-uprof.ps1` (`nm`) |
| Build | `RelWithDebInfo` s `-O2 -g -DNDEBUG -fno-omit-frame-pointer` izgrađen i testiran (11/11), vidi [status Dana 1](dan-1-status.md) |
| gprof | probano s `-pg`: izgradnja i izvršavanje prolaze, ali `gprof` ispiše prazan flat profil, ne koristi se |

### Probno mjerenje: 10 najvrućih adresa pretvorenih u funkcije

| Adresa | CPU_TIME (s) | Funkcija |
|---|---|---|
| 0x14000cc1a | 0.0820 | `PressureSolver::solve` |
| 0x14000cde4 | 0.0760 | `PressureSolver::solve` |
| 0x14000cc00 | 0.0480 | `PressureSolver::solve` |
| 0x14000cdcc | 0.0320 | `PressureSolver::solve` |
| 0x14000cde1 | 0.0310 | `PressureSolver::solve` |
| 0x14000cea1 | 0.0270 | `PressureSolver::solve` |
| 0x14000ccc3 | 0.0200 | `PressureSolver::solve` |
| 0x14000cd06 | 0.0120 | `PressureSolver::solve` |
| 0x14000921c | 0.0120 | `FLIPSimulator::extrapolateVelocities` |
| 0x14000cef4 | 0.0110 | `PressureSolver::solve` |

Zbir po funkciji: `PressureSolver::solve` 0.339 s (najmanje 36.8% od 0.922 s), `FLIPSimulator::extrapolateVelocities` 0.012 s (najmanje 1.3%). Postoci su donja granica jer `report.csv` sadrži samo 10 najvrućih adresa. Ovo je probni run s jednim ponavljanjem i Release buildom, pa nije konačno mjerenje.

### Profil v0-naive na RelWithDebInfo buildu (2.12.2026, R1)

`collect --config tbp` nad `fluid_sim.exe --reference --version v0-naive --repeats 5`, laptop na punjaču, programi zatvoreni, OneDrive pauziran. Pod profilerom medijan 940.617 ms (4.703 ms/korak), službeno mjerenje bez profilera 926.043 ms (4.630 ms/korak). Ukupno CPU vrijeme procesa 4.693 s. uProf je imena funkcija ispisao sam, bez skripte.

| Funkcija | CPU_TIME (s) | Udio |
|---|---|---|
| `PressureSolver::solve` | 2.468 | 52.6% |
| `FLIPSimulator::interpolateU` | 0.675 | 14.4% |
| `FLIPSimulator::interpolateV` | 0.523 | 11.1% |
| `FLIPSimulator::particleToGrid` | 0.263 | 5.6% |
| `FLIPSimulator::updateParticlePositions` | 0.242 | 5.2% |
| `FLIPSimulator::extrapolateVelocities` | 0.224 | 4.8% |
| `FLIPSimulator::gridToParticle` | 0.087 | 1.9% |
| `PressureSolver::computeDivergence` | 0.049 | 1.0% |
| `FLIPSimulator::applyBoundaryConditions` | 0.035 | 0.7% |
| `PressureSolver::computeMaxDivergence` | 0.029 | 0.6% |

Napomena: `scripts/resolve-uprof.ps1` ne ispiše tabelu kad report već sadrži imena (nema adresa za pretvaranje).

### Hotspots s call stackom (2.12.2026, R1)

`collect --config hotspots -g`, isti benchmark. Ukupno 3.76 s, `FLIPSimulator::step` je 98.94%. Inclusive vrijeme po fazama:

| Faza | Inclusive (s) | Udio |
|---|---|---|
| `solvePressure` | 2.11 | 56.12% |
| `updateParticlePositions` (advekcija) | 0.84 | 22.34% |
| `gridToParticle` | 0.28 | 7.45% |
| `particleToGrid` | 0.25 | 6.65% |
| `extrapolateVelocities` | 0.16 | 4.26% |
| `applyBoundaryConditions` | 0.05 | 1.33% |
| `handleCollisions` | 0.04 | 1.06% |
| `updateCellTypes` | 0.02 | 0.53% |

Nalazi: 98.6% vremena `PressureSolver::solve` je u samoj funkciji (petlja solvera). `interpolateU` (0.56 s) zove većinom advekcija (0.47 s, 84%), a manji dio `gridToParticle` (0.09 s). `interpolateV` (0.34 s): 0.21 s pod advekcijom, ostatak pod `gridToParticle`. Dokaz: `profili/v0-naive/report-callstack.csv`. Uzorci su u koracima od 0.01 s, pa su vrijednosti ispod 0.05 s neprecizne.

### Šta još nije provjereno

- Redovi R2 do R4 u tabeli specifikacija (popunjavaju ostali članovi tima).

### Preostalo za Osobu A (na kraju dana, poslije Osobe B i C)

- [x] Profiliranje s pravim referentnim pokretanjem na `RelWithDebInfo` buildu (2.12.2026, vidi ispod).
- [x] Dokaz sačuvan: [uProf izvoz R1](../../profiles/R1/v0-naive/report.csv).
- [x] Prvih 5 funkcija upisano u `02-Tabela-rezultata.md`.
- [x] Konfiguracija `hotspots` s call stackom na `RelWithDebInfo` buildu (rezultat ispod).
- [x] Power mode za R1 upisan (Best performance).
