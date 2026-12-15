# Amdahlova analiza Incompressible Fluid Simulation

Mjerenja su izvedena 15. decembra 2026. na AMD Ryzen 5 3500U s četiri fizičke jezgre i osam logičkih procesora, na Windowsu 10, uz napajanje iz mreže i profil Balanced. Korišteni su MSYS2 UCRT64, GCC 16.2.0, libgomp i CMake Release. Poređenje obuhvata stanje prije spajanja G2P-a i RK2 advekcije (`42b858c`) i stanje poslije spajanja na `main`-u (`a0e7ade`). Obje verzije koriste postojeći `schedule(static)`.

## Ulaz i postupak mjerenja

- Za svaku mrežu oba builda koriste isti dam-break slučaj iz `referenceConfig()`, 200 koraka, seed 42, vremenski korak 1/60 s, FLIP α = 0,95 i do 100 Jacobi iteracija s tolerancijom 10⁻⁴. Na mrežama 128 × 128, 256 × 256 i 399 × 399 ima redom 13.137, 53.504 i 131.100 čestica. Za domenu širine 4 i poluprečnik čestice 0,01, mreža 399 × 399 zadovoljava uslov da je poluprečnik manji od veličine ćelije. [Referentna konfiguracija](../src/Benchmark.cpp#L182) · [Validacija konfiguracije](../src/FLIPSimulator.cpp#L157)
- `sequential` i `openmp` koriste iste FP opcije. Eksplicitni SIMD i automatska vektorizacija su isključeni u oba režima, čime se mjeri doprinos OpenMP niti. U OpenMP seriji veličina tima provjerena je za 1, 2, 4 i 8 niti uz `OMP_DYNAMIC=FALSE`. Redoslijed slučajeva miješan je u svakoj rundi. Ukupno je izvedeno 150 referentnih mjerenja bez instrumentacije, po pet za svaku kombinaciju verzije, mreže i režima. [Konfiguracija builda](../CMakeLists.txt) · [Sirova vremena i kontrole](../benchmarks/amdahl/raw-scaling.csv)
- Mjeri se petlja fizike. Inicijalizacija je izvan imenitelja i zabilježena je odvojeno u profilnoj seriji. Renderovanje, zapisivanje kadrova, računanje kontrolnih brojeva i opcionalna dijagnostika odvijaju se izvan referentnog vremena ili su isključeni. Kontrole su broj čestica, aritmetičke sredine koordinata i kinetička energija. Skripte ih provjeravaju preko verzija, režima, serija i profila. [Referentna petlja](../src/Benchmark.cpp#L224) · [Profilne serije i inicijalizacija](../benchmarks/amdahl/profil-serije.csv)
- Trideset dodatnih sekvencijalnih prolaza, po pet za svaku verziju i mrežu, mjeri ekskluzivna vremena. C++ mjeri intervale oko cijelih petlji ili podfaza, uz izdvajanje ugniježđenih intervala iz roditeljskog vremena. Profil ne mijenja pragove ni iteracije. Svaki interval dobiva oznaku prema tačno onom pragu koji postojeći kod koristi za ulazak u OpenMP granu s najmanje dvije niti. [Instrumentacija](../include/AmdahlProfile.hpp) · [Sirovi podaci profila](../benchmarks/amdahl/raw-profile.csv)

`scripts/benchmark-modes.py` i `--reference-details` već pružaju referentni ulaz, provjeru rezultata i pet širokih grupa faza. Novo mjerenje zadržava taj ulaz i odvojeno mjeri podfaze koje se u starom grupisanju nalaze pod istim tajmerom. Postojeći AMD uProf skript i arhivirani profili služe za pronalaženje funkcija s mnogo CPU uzoraka. U ovoj analizi procenti dolaze iz novog mjerenja zidnog vremena sekvencijalnog koraka. Zasebni prolazi s `--reference-details` pokazuju i raspodjelu vremena pri osam niti. [Infrastruktura benchmarka](metodologija.md) · [Postojeći uProf skript](../scripts/profile-uprof.ps1) · [UProf profili R2](../profiles/R2/zavrsna-evaluacija/)

## Vrijeme i procenti prije i poslije

Vrijeme faze je zbir ekskluzivnih intervala iz pet profilnih prolaza podijeljen s ukupno 1.000 koraka. Udio je isti zbir podijeljen zbirom vremena svih profiliranih faza. U tabeli je **ms/korak (udio u ukupnom vremenu)**. Sitne razlike u zbiru procenta potiču od zaokruživanja. [Sve faze i udjeli](../benchmarks/amdahl/faze.csv) · [Podfaze s OpenMP oznakom](../benchmarks/amdahl/podfaze.csv)

| Faza | 128² prije | 128² poslije | 256² prije | 256² poslije | 399² prije | 399² poslije |
|---|---:|---:|---:|---:|---:|---:|
| P2G | 0,331 (15,12%) | 0,340 (14,73%) | 1,426 (13,74%) | 1,401 (14,02%) | 3,730 (13,33%) | 3,604 (13,19%) |
| Označavanje ćelija | 0,053 (2,42%) | 0,049 (2,14%) | 0,215 (2,07%) | 0,209 (2,09%) | 0,639 (2,28%) | 0,595 (2,18%) |
| Ekstrapolacija brzina | 0,086 (3,94%) | 0,089 (3,86%) | 0,308 (2,97%) | 0,282 (2,83%) | 0,601 (2,15%) | 0,655 (2,40%) |
| Kopiranje prethodnih brzina | 0,008 (0,37%) | 0,008 (0,36%) | 0,066 (0,64%) | 0,064 (0,64%) | 0,238 (0,85%) | 0,199 (0,73%) |
| Gravitacija | 0,020 (0,91%) | 0,021 (0,89%) | 0,081 (0,78%) | 0,083 (0,83%) | 0,211 (0,76%) | 0,211 (0,77%) |
| Granični uslovi brzina na mreži | 0,0013 (0,06%) | 0,0013 (0,05%) | 0,0039 (0,04%) | 0,0039 (0,04%) | 0,0177 (0,06%) | 0,0132 (0,05%) |
| Pressure Solver | 0,359 (16,39%) | 0,394 (17,06%) | 1,213 (11,69%) | 1,115 (11,16%) | 2,619 (9,36%) | 2,605 (9,54%) |
| G2P | 0,267 (12,17%) | — | 1,127 (10,86%) | — | 2,851 (10,19%) | — |
| Advekcija | 1,065 (48,57%) | — | 5,933 (57,18%) | — | 17,065 (61,00%) | — |
| Spojeni G2P i advekcija | — | 1,404 (60,86%) | — | 6,832 (68,38%) | — | 19,432 (71,13%) |
| Preostali trošak koraka | 0,0012 (0,05%) | 0,0010 (0,04%) | 0,0028 (0,03%) | 0,0024 (0,02%) | 0,0052 (0,02%) | 0,0049 (0,02%) |
| **Ukupno, instrumentovano** | **2,192** | **2,308** | **10,376** | **9,991** | **27,976** | **27,320** |

Poslije optimizacije G2P i advekcija dijele prolaz kroz `particles` i početne uzorke brzine. Zajednički interval je izmjeren neposredno. Odvojena vremena postoje za prethodnu verziju. Provjere sudara čestica uračunate su u advekciju prije spajanja odnosno u zajedničko vrijeme poslije spajanja. Poseban red za granične uslove obuhvata dva poziva `applyBoundaryConditions()` po koraku. Nuliranje ruba divergencije i posebne korekcije uz rub pripadaju Pressure Solveru. Inicijalizacija je na novom `main`-u prosječno trajala 0,788, 3,329 i 7,692 ms **po pokretanju**, redom za tri mreže. [Izvor toka koraka](../src/FLIPSimulator.cpp#L294) · [Fazni CSV](../benchmarks/amdahl/faze.csv)

| Mreža | Verzija | Sekvencijalni udio | Udio koji koristi OpenMP s ≥2 niti | Granica ubrzanja |
|---|---|---:|---:|---:|
| 128 × 128 | Prije | 39,27% | 60,73% | 2,547× |
| 128 × 128 | Poslije | 39,15% | 60,85% | 2,554× |
| 256 × 256 | Prije | 31,95% | 68,05% | 3,129× |
| 256 × 256 | Poslije | 31,63% | 68,37% | 3,162× |
| 399 × 399 | Prije | 28,81% | 71,19% | 3,471× |
| 399 × 399 | Poslije | 28,87% | 71,13% | 3,463× |

![Sekvencijalni i OpenMP dio prema udjelu sekvencijalnog vremena](../benchmarks/amdahl/udjeli.png)

## OpenMP pokrivenost po petljama

| Dio koda | Postojeća paralelizacija | Put na tri testirane mreže |
|---|---|---|
| `particleToGrid` | Nuliranje, scatter čestica u U/V i akumulacija težina izvode se sekvencijalno. Normalizacija ima SIMD u režimima koji ga uključuju. | Sekvencijalno. Scatter je 0,298 / 1,196 / 3,018 ms po koraku poslije. [Izvor](../src/FLIPSimulator.cpp#L366) |
| `updateCellTypes` | Reset redova ima `parallel for` od 262.144 ćelije. Označavanje `FLUID` prolazi kroz čestice uz moguće upise u istu ćeliju. | I reset i označavanje su sekvencijalni. Vrijeme reseta i upisa je razdvojeno. [Izvor](../src/FLIPSimulator.cpp#L414) |
| `extrapolateFaces` i `savePreviousVelocities` | Inicijalizacija i formiranje fronta, prosječenje i upis sloja idu sekvencijalno. Prosječenje i upis imaju opcionalni SIMD. `std::copy` nema OpenMP podjelu. | Sekvencijalno. Faze fronta su mjerene odvojeno. [Izvor](../src/FLIPSimulator.cpp#L467) |
| `applyGravity` | Obrada rubnih stupaca je sekvencijalna. Unutrašnji redovi imaju `parallel for` od 262.144 ćelije. | Rub i unutrašnjost su sekvencijalni. [Izvor](../src/FLIPSimulator.cpp#L556) |
| Divergencija i gradijent pritiska | Rubovi se obrađuju sekvencijalno. Petlje po unutrašnjim redovima imaju `parallel for` od 262.144 ćelije. | Svi dijelovi su sekvencijalni. [Divergencija](../src/PressureSolver.cpp#L96) · [Gradijent](../src/PressureSolver.cpp#L334) |
| Priprema i Jacobi | Nuliranje pritiska, sastavljanje `fluidIdx/rhs/nNb` i kopija rezultata su sekvencijalni. Od 65.536 aktivnih ćelija, update i redukcija reziduala dijele ćelije između niti. Odluka o konvergenciji se izvršava u `omp single`. | Nijedan korak ne aktivira paralelnu Jacobi granu. Priprema, update, redukcija, kontrola i kopija imaju zasebne intervale. [Izvor](../src/PressureSolver.cpp#L160) |
| G2P i advekcija | Od 4.096 čestica i s više od jedne niti, prije su aktivne dvije `parallel for` petlje, a poslije jedna. Čestice dijele čitanje mreže i upisuju svoje parcijalne rezultate. Uzastopni RK2 podkoraci iste čestice zavise jedni od drugih. | Prag čestica je pređen u svih 200 koraka i u obje verzije. Priprema pokazivača i konstanti je sekvencijalna. [G2P](../src/FLIPSimulator.cpp#L675) · [Advekcija](../src/FLIPSimulator.cpp#L740) · [Spojena petlja](../src/FLIPSimulator.cpp#L808) |
| Granični uslovi | Četiri kratka prolaza po rubu mreže imaju opcionalni SIMD. Zidni clamp čestice dio je njenog RK2 posla. | Zidne brzine su sekvencijalne. Clamp čestice je unutar paralelne petlje kad je ona aktivna. Dijagnostičke redukcije divergencije isključene su iz benchmarka. [Rub mreže](../src/FLIPSimulator.cpp#L617) · [Dijagnostika](../src/PressureSolver.cpp#L477) |

Testirane mreže imaju 16.384, 65.536 i 159.201 ukupnu ćeliju. Nijedna ne dostiže 262.144 za mrežne petlje. Najviše izmjerenih **aktivnih** ćelija po mreži bilo je 3.344, 13.617 i 32.913, jednako u obje verzije. Jacobi je izvršio ukupno 20.000, 20.000 i 14.430 iteracija kroz 200 koraka. Model stoga računa update i rezidual u sekvencijalni dio svih šest slučajeva. [Broj aktivnih ćelija, iteracija i regija](../benchmarks/amdahl/jacobi.csv)

## Amdahl i stvarno skaliranje

Neka je `p` udio izmjerenog sekvencijalnog vremena u petljama koje ispunjavaju OpenMP uslov, a `s = 1 − p` ostatak. Za isti problem, teorijsko ubrzanje je `S(n) = 1 / (s + p/n)`, a granica je `S(∞) = 1/s`. Model pretpostavlja ravnomjerno dijeljenje posla i jednaku brzinu izvršavanja po niti. Stvarno ubrzanje je `medijan(T_sequential) / medijan(T_OpenMP,n)` na istoj mreži i reviziji. CSV dodatno daje skaliranje prema OpenMP buildu na jednoj niti, kvartile vremena i razliku `T_OpenMP,n − T_ideal,n`. [Amdahlov rad iz 1967.](https://doi.org/10.1145/1465482.1465560) · [Izračuni i ponavljanja](../benchmarks/amdahl/ubrzanje.csv)

Svaka ćelija u tabeli prikazuje **model / izmjereno**.

| Mreža | Verzija | 1 nit | 2 niti | 4 niti | 8 niti |
|---|---|---:|---:|---:|---:|
| 128 × 128 | Prije | 1,000 / 0,981× | 1,436 / 1,075× | 1,837 / 1,265× | 2,134 / 1,419× |
| 128 × 128 | Poslije | 1,000 / 0,982× | 1,437 / 1,042× | 1,840 / 1,399× | 2,139 / 1,472× |
| 256 × 256 | Prije | 1,000 / 1,055× | 1,516 / 1,191× | 2,042 / 1,510× | 2,472 / 1,722× |
| 256 × 256 | Poslije | 1,000 / 0,971× | 1,519 / 1,107× | 2,053 / 1,459× | 2,489 / 1,713× |
| 399 × 399 | Prije | 1,000 / 0,997× | 1,553 / 1,252× | 2,146 / 1,610× | 2,652 / 1,835× |
| 399 × 399 | Poslije | 1,000 / 0,966× | 1,552 / 1,223× | 2,143 / 1,586× | 2,648 / 1,816× |

![Teorijsko i stvarno ubrzanje kroz 1, 2, 4 i 8 niti](../benchmarks/amdahl/amdahl-vs-mjerenje.png)

Na osam niti poslije optimizacije izmjereno je 1,435, 5,681 i 14,214 ms/korak. To je približno 5,4%, 4,3% i 0,8% kraće od prethodne verzije na osam niti. To poređenje drži mrežu i broj niti fiksnim. Amdahlova tabela koristi sekvencijalno vrijeme svake verzije kao njen nazivnik. Na 256 × 256 i 399 × 399 novi apsolutni medijan je kraći, dok omjer prema vlastitoj sekvencijalnoj osnovi opada. [Vremena i kvartili](../benchmarks/amdahl/ubrzanje.csv)

Na novom `main`-u s osam niti stvarni korak traje oko 0,448, 1,771 i 4,467 ms duže od idealnog modela na tri mreže. Odstupanje obuhvata dijeljenje fizičkih jezgri između dva SMT toka, pokretanje i završetak OpenMP regija, različit broj RK2 podkoraka po čestici, pristupe zajedničkim podacima i varijaciju mjerenja. Ovi prolazi ne razdvajaju pojedinačne uzroke odstupanja. U režimu s jednom OpenMP niti petlje koriste svoje sekvencijalne grane, a izmjereni omjer prema zasebnom sekvencijalnom buildu blago odstupa od 1 zbog razlika među buildovima i serijama. Čisti model računa 1,000×, a skaliranje unutar istog OpenMP builda po definiciji polazi od 1,000×. [CSV s razlikom prema idealnom vremenu](../benchmarks/amdahl/ubrzanje.csv)

## Uska grla i naredni eksperimenti

Zasebno mjerenje postojećom opcijom `--reference-details` potvrđuje da P2G s mrežnim poslovima zauzima 36,95–38,79% vremena na osam niti. Na 128 × 128 ta grupa je najveća pojedinačna grupa, 0,541 ms/korak prema 0,467 ms za spojeni G2P i advekciju. Na 399 × 399 spojena petlja troši 5,767 ms, P2G s mrežnim poslovima 5,415 ms, a pritisak s rubnim uslovima 2,570 ms. Ovo su prosjeci tri nezavisna fazna prolaza. Medijani iz tabele ubrzanja dolaze iz posebne serije ukupnih vremena. [OpenMP faze s osam niti](../benchmarks/amdahl/openmp-faze.csv) · [Sirovi fazni prolazi](../benchmarks/amdahl/raw-phases.csv)

1. **P2G scatter.** Na 399 × 399 `particleToGrid()` uzima 3,604 ms/korak, od čega je 3,018 ms scatter. Čestice akumuliraju brzine i težine u susjedna U/V lica pa direktan `omp parallel for` stvara sukobe pri upisu. Prvo testirati blokove mreže s lokalnim akumulatorima i determinističkim spajanjem rubova. Jednostavniji prvi eksperiment je paralelna normalizacija nezavisnih lica uz mjerenje praga. Trošak nultih ispuna i kopiranja treba mjeriti s obzirom na propusnost memorije. Pri izmjeni redoslijeda sabiranja provjeriti numeričke kontrole i toleranciju. [P2G izvor](../src/FLIPSimulator.cpp#L366) · [Ekskluzivna vremena](../benchmarks/amdahl/podfaze.csv)
2. **Pressure Solver.** Na 399 × 399 poslije spajanja ukupno košta 2,605 ms/korak. Jacobi update uzima 1,023 ms, rezidual 0,126 ms, korekcija unutrašnjih lica 0,657 ms, a priprema aktivnog skupa 0,207 ms. Zasebno izmjeriti niži prag za Jacobi i za mrežne redove uz isti seed, kriterij konvergencije i broj niti. Za pripremu aktivnog skupa probati brojanje po bloku i deterministički prefix sum za popunu `fluidIdx/rhs/nNb`; sada `push_back` i zajednički maksimum vežu rad za jednu nit. Za stabilnu predmemoriju testirati raspodjelu aktivnih indeksa po uzastopnim redovima i odvojeno mjeriti propusnost. [Izvor Jacobi rješavača](../src/PressureSolver.cpp#L160) · [Podfaze](../benchmarks/amdahl/podfaze.csv)
3. **G2P i RK2 advekcija.** Poslije spajanja zajednička faza čini 60,86–71,13% sekvencijalnog vremena. Ponovno koristi početne uzorke `picVx/picVy`, čita trenutna i prethodna U/V polja te mijenja lokalnu česticu. `substeps` zavisi od brzine pa jednaki brojevi čestica po niti mogu imati različit trošak. Na svakoj mreži posebno uporediti blokove i strategije raspoređivanja i prikupiti broj RK2 podkoraka i vrijeme po niti. Za lokalnost probati prostorno grupisanje čestica za čitanje mreže i odvojeno testirati raspored AoS/SoA. Promjenu redoslijeda čestica pri predaji P2G-u validirati zbog FP sabiranja. [Spojena petlja](../src/FLIPSimulator.cpp#L808)
4. **Granični uslovi i mrežni prolazi.** Eksplicitni rubovi mreže uzimaju oko 0,04–0,06% vremena. Očuvati redoslijed nuliranja i kopiranja slobodnog klizanja. Ako budu dio većeg paralelnog regiona, izmjeriti spajanje rubnih operacija u postojeće prolaze, bez posebnog pokretanja tima za svaki rub. Kod ekstrapolacije prvo testirati nezavisno preslikavanje `candidates → values`, uz razdvajanje pripreme i upisa sloja. Front ima zavisnosti između slojeva i moguća dvostruka otkrivanja istog lica. [Rubovi](../src/FLIPSimulator.cpp#L617) · [Front ekstrapolacije](../src/FLIPSimulator.cpp#L467)
5. **Sinhronizacija.** Na testiranom opterećenju broj paralelnih regija po česticama smanjen je sa 400 na 200 po prolazu od 200 koraka. Paralelni Jacobi, kad pređe prag, drži jedan tim i ima implicitnu barijeru nakon svake update iteracije, te još tri na provjeri konvergencije (`single`, `reduction`, `single`). Reducirani rezidual čita kompletan novi sloj pa te zavisnosti treba očuvati pri svakoj promjeni rasporeda. Na testovima je broj Jacobi barijera nula. Na opterećenju koje aktivira Jacobi treba izmjeriti vrijeme rada i čekanja po niti prije mijenjanja barijera. [Izvor sinhronizacije](../src/PressureSolver.cpp#L212) · [OpenMP specifikacija](https://www.openmp.org/spec-html/5.2/openmpse66.html) · [Izmjerena aktivacija](../benchmarks/amdahl/jacobi.csv)
6. **Memorijski pristupi.** Scatter zapisuje susjedna lica i težine, G2P/RK2 radi indirektna čitanja više polja, a Jacobi prolazi kroz `fluidIdx` uz četiri susjeda, dva pritisna bafera i nizove RHS i broja susjeda. Nuliranja i kopije imaju sekvencijalni pristup i linearni promet. Prioritet mjerenja su promašaji predmemorije i propusnost za P2G i spojeni G2P/RK2 te uticaj SMT-a. Vrijeme podfaza daje osnovu za izbor, a brojači predmemorije i memorijskog prometa bili bi zaseban eksperiment. [MAC mreža](../src/Grid.cpp) · [Skripta za AMD uProf](../scripts/profile-uprof.ps1)

## Komande za ponavljanje

Primjer je za PowerShell u korijenu grane `dodatno`. Potrebni su Git, CMake, Ninja, GCC s libgomp i Python s Matplotlibom. Zabilježene su zasebne izvršne datoteke za oba izvorna commita i za instrumentovane sekvencijalne buildove.

```powershell
$repo = (Get-Location).Path
$work = Join-Path $repo 'output/amdahl-local'
New-Item -ItemType Directory -Path $work | Out-Null
$before = Join-Path $work 'before'
$after = Join-Path $work 'after'
$builds = Join-Path $work 'builds'
$data = Join-Path $work 'results'

git clone --local --no-hardlinks $repo $before
git -C $before switch --detach 42b858c21009fc800420ffe0bf6575b4f780e6e2
git clone --local --no-hardlinks $repo $after
git -C $after switch --detach a0e7adec7b3cbf1695cda61db817fe77f944cd49

$env:Path = "C:/msys64/ucrt64/bin;$env:Path"
$ompRoot = $null
# Ako je libgomp raspakovan izdvojeno, postavi $ompRoot na njegov ucrt64 direktorij.

function Build-Amdahl($Source, $Name, $Mode, [switch]$Profile) {
    $build = Join-Path $builds $Name
    $flags = @()
    if ($Profile) { $flags += '-DFLUID_AMDAHL_PROFILE=ON' }
    if ($Mode -eq 'openmp' -and $ompRoot) {
        $env:Path = "$ompRoot/bin;$env:Path"
        $flags += "-DCMAKE_EXE_LINKER_FLAGS=-L$ompRoot/lib"
        $flags += "-DOpenMP_gomp_LIBRARY=$ompRoot/lib/libgomp.dll.a"
    }
    cmake -S $Source -B $build -G Ninja -DCMAKE_CXX_COMPILER=g++ `
      -DCMAKE_BUILD_TYPE=Release "-DFLUID_BENCHMARK_MODE=$Mode" -DBUILD_SFML_VIEWER=OFF @flags
    if ($LASTEXITCODE) { throw "CMake $Name" }
    cmake --build $build --parallel 4
    if ($LASTEXITCODE) { throw "Build $Name" }
}

Build-Amdahl $before before-sequential sequential
Build-Amdahl $before before-openmp openmp
Build-Amdahl $after after-sequential sequential
Build-Amdahl $after after-openmp openmp
git -C $before apply (Join-Path $repo 'scripts/amdahl-before.patch')
if ($LASTEXITCODE) { throw 'Patch prethodne revizije' }
Copy-Item (Join-Path $repo 'include/AmdahlProfile.hpp') (Join-Path $before 'include')
Build-Amdahl $before before-profile sequential -Profile
Build-Amdahl $repo after-profile sequential -Profile

$runner = Join-Path $repo 'scripts/benchmark-amdahl.py'
$argsCommon = @('--build-root', $builds, '--output', $data,
                '--machine', 'R2 AMD Ryzen 5 3500U', '--sizes', '128', '256', '399')
if ($ompRoot) { $argsCommon += @('--openmp-root', $ompRoot) }
python $runner scaling @argsCommon --threads 1 2 4 8 --samples 5
python $runner profile @argsCommon --samples 5
python $runner phases @argsCommon --threads 1 2 4 8 --samples 3
python scripts/report-amdahl.py --data $data --output $data
```

`raw-scaling.csv` čuva vremena svake konfiguracije. `raw-profile.csv` čuva ekskluzivne intervale i oznaku OpenMP uslova, a `raw-phases.csv` je izlaz zasebnog mjerenja faza s osam niti. `faze.csv`, `podfaze.csv` i `openmp-faze.csv` sadrže agregate. `udjeli.csv` i `ubrzanje.csv` sadrže procente, teorijske i stvarne rezultate. `jacobi.csv` daje broj iteracija, aktivnih ćelija, regija i izvedeni broj barijera. Grafovi su spremljeni u PNG i SVG formatu. [Direktorij svih nalaza](../benchmarks/amdahl/)
