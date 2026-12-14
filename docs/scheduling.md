# OpenMP II — raspoređivanje iteracija

## Pokretanje na ovom računaru

PowerShell, Windows 11, MSYS2 UCRT64, GCC 16.2.0, Ninja, CMake, Python 3.14 i Matplotlib 3.11.2.
Lokalni paket `mingw-w64-ucrt-x86_64-libgomp` 16.2.0-4 je raspakovan u
`build-libgomp` jer biblioteka nedostaje u sistemskoj instalaciji. SHA-256 paketa
`f34d39ab72a0a202dc18504db82aee4ab2a7cec9bc5c10daffdb9c22d87a1f90`
odgovara lokalnoj bazi paketa MSYS2. Ovaj direktorij je izvan Git verzionisanja.

```powershell
Set-Location "$HOME\Desktop\incompressible-fluid-simulation"
$omp = (Resolve-Path .\build-libgomp).Path.Replace('\','/')
$env:Path = "$omp/bin;C:\msys64\ucrt64\bin;$env:Path"
cmake -S . -B build-scheduling -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release -DFLUID_BENCHMARK_MODE=openmp -DFLUID_SCHEDULING=ON -DBUILD_SFML_VIEWER=OFF "-DCMAKE_EXE_LINKER_FLAGS=-L$omp/lib" "-DOpenMP_gomp_LIBRARY=$omp/lib/libgomp.dll.a"
cmake --build build-scheduling --parallel 4
$env:OMP_NUM_THREADS = '4'
$env:OMP_DYNAMIC = 'FALSE'
$env:OMP_SCHEDULE = 'static'
ctest --test-dir build-scheduling --output-on-failure
py -3.14 scripts/benchmark-scheduling.py --threads 4 --grid 128 --repeats 10 --chunks 1 2 4 8 16 32 64 128 256 --output "benchmarks/run-$(Get-Date -Format yyyyMMdd-HHmmss)"
```

Na drugom računaru sa kompletnim UCRT64 alatom i instaliranim paketom
`mingw-w64-ucrt-x86_64-libgomp` postavi `$omp = 'C:/msys64/ucrt64'`.
Ako nedostaje Matplotlib, pokreni `py -3.14 -m pip install matplotlib`.
U MSYS2 UCRT64 terminalu s instaliranim Ninja, CMake, GCC, libgomp i Python Matplotlib paketima koriste se iste CMake opcije bez posljednja dva argumenta za lokalni libgomp i `python` umjesto `py -3.14`.

Skripta odbija prepisati postojeći raw.csv. Za obnovu grafa i zbirne tabele iz priložene serije pokreni iz korijena projekta

```powershell
py -3.14 scripts/benchmark-scheduling.py --plot-only --output benchmarks/scheduling
```

Za druge serije navedi iste parametre kao pri mjerenju. Argument `--grid N` bira kvadratnu mrežu N × N. Na malim mrežama provjeri pragove paralelizacije. S jednom niti ili premalo posla simulacija može teći potpuno sekvencijalno.

## Šta se mjeri

Osnova je commit `42b858c` uz izmjene za ovaj eksperiment. Računar ima AMD Ryzen 3 3300U s četiri jezgre i četiri logička procesora. Aktivna shema napajanja je Balanced. Režim openmp isključuje eksplicitni SIMD i automatsku vektorizaciju. Release koristi GCC s efektivnim opcijama -O3 -march=native -ffp-contract=off -fopenmp.

Opcija FLUID_SCHEDULING je inicijalno isključena. Kada je uključena, samo fluid_sim koristi schedule(runtime) za postojeće OpenMP for petlje. Kod ne poziva omp_set_schedule. Skripta uklanja naslijeđene OMP_ i GOMP_ postavke pa svakom procesu postavlja OMP_NUM_THREADS, OMP_DYNAMIC=FALSE i OMP_SCHEDULE. Prije oba prolaza provjerava se omp_get_schedule i veličina tima iz omp_get_num_threads u postojećoj probnoj paralelnoj regiji. Nema dodatnih brojača u vremenski mjerenim petljama. Kod auto se ne tumači vrijednost chunka koju vrati GCC.

Referentni dam-break koristi seed 42, 4 čestice po popunjenoj ćeliji pri inicijalizaciji, 13 137 čestica na mreži 128 × 128, dt = 1/60 s, FLIP α = 0,95, najviše 100 Jacobi iteracija i toleranciju 10⁻⁴. Za sve konfiguracije koristi se ista funkcija referenceConfig(). Jedno mjerenje obuhvata 200 koraka bez inicijalizacije, renderovanja, dijagnostike, pisanja datoteka, pokretanja procesa i kompajliranja. Svaka od deset rundi prolazi svih 29 konfiguracija u izmiješanom redoslijedu sa sjemenom 42. Prvi prolaz je static bez bloka.

Za svaki red u raw.csv pokreće se --reference --repeats 1 uz --reference-details. Zato ponavljanja označava jedan prolaz po procesu, a ponavljanje je redni broj runde. Ukupno vrijeme dijeli se sa 200. Faze dolaze iz zasebne simulacije stepTimed s istim ulazom. Zbir njihovih medijana ne mora odgovarati medijanu ukupnog vremena. Benchmark.cpp poredi kontrole oba prolaza, a Python poredi prosječne x i y koordinate i kinetičku energiju s prvom static simulacijom uz apsolutnu i relativnu toleranciju 10⁻⁹. Broj čestica mora se poklapati tačno.

U summary.csv vremena su u ms/korak. Min, Q1, medijan, Q3 i maksimum opisuju deset mjerenja, uz uključivu interpolaciju kvartila. Ubrzanje je medijan static bez bloka podijeljen medijanom posmatrane konfiguracije. Vrijednost veća od 1 znači kraće vrijeme. Prazan chunk označava nezavisnu referencu. PNG i SVG prikazuju isti graf. Horizontalne linije su dvije izmjerene reference.

## Kako tumačiti rezultat

Prag za mrežne petlje iznosi 262 144 ćelije, za Jacobi 65 536 aktivnih ćelija, a za čestice 4 096. Na mreži 128 × 128 samo gridToParticle i updateParticlePositions prelaze svoje pragove. Za ovu mrežu chunk označava broj čestica. Promjene vremena drugih faza pokazuju i varijabilnost mjerenja.

Static bez bloka dodjeljuje nitima približno jednake uzastopne dijelove. Static s blokom ciklično raspoređuje blokove od c iteracija. Dynamic traži novi blok kad nit završi prethodni. Guided postepeno smanjuje blokove uz donju granicu c osim za ostatak. Auto prepušta odluku implementaciji. Slična vremena ne otkrivaju koji je algoritam izabran za auto.

Mali blokovi mogu pomoći pri nejednakom radu, ali dynamic tada češće dijeli posao. Kod 13 137 čestica dynamic,1 ima 13 137 blokova po petlji, a dynamic,256 ima 52. Veliki blokovi mogu ostaviti pojedine niti bez posla pri kraju. Uzastopni pristup česticama može poboljšati lokalnost. Ako različite niti pišu u susjedne čestice na istoj keš liniji, moguć je false sharing. Za potvrdu tih mehanizama trebali bi brojači keša i vremena rada po niti. Ovaj eksperiment mjeri trajanje faza i cijelog koraka.

## Rezultati serije na četiri niti

[Graf](../benchmarks/scheduling/scheduling.png) · [Sva mjerenja](../benchmarks/scheduling/raw.csv) · [Medijani](../benchmarks/scheduling/summary.csv)

| Konfiguracija | Medijan ms/korak | Q1–Q3 | Ubrzanje prema static |
|---|---:|---:|---:|
| Static | 2,303 | 1,651–3,361 | 1,000× |
| Static, 128 | 1,703 | 1,541–2,255 | 1,352× |
| Dynamic, 128 | 1,877 | 1,695–2,731 | 1,227× |
| Guided, 2 | 1,736 | 1,524–1,881 | 1,326× |
| Auto | 2,272 | 1,816–4,182 | 1,014× |

Tabela prikazuje obje reference i najniži medijan svake strategije s promjenjivim blokom. Svih 290 glavnih prolaza dalo je prosječni x = 1,821539885, prosječni y = 0,077361223 i kinetičku energiju 507,133683767. Sve kontrole faznih prolaza su prošle.

Static,128 skratio je medijan za 26,0 % prema static bez bloka. Guided,2 je zaostao samo 0,033 ms/korak. Njihovi kvartilni rasponi se preklapaju. Static bez bloka varirao je od 1,563 do 21,467 ms/korak. Sva mjerenja su zadržana. Poredak je opis ove serije, a mala razlika između vodećih konfiguracija zahtijeva ponovnu provjeru pri stabilnom opterećenju računara.

Dynamic,1 imao je medijan 3,027 ms/korak prema 1,877 za dynamic,128. U fazi G2P medijan se smanjio sa 0,684 na 0,265 ms, a u advekciji sa 0,942 na 0,720 ms. Obrazac je u skladu s većim troškom čestog dodjeljivanja malih blokova. Guided,1 je ostvario 1,971 ms/korak. Kod guided parametar 1 dopušta i veće početne blokove. Mjerenje ne izdvaja uzrok razlike.

Veći blok nije uvijek bio bolji. Static,256 porastao je na 3,177 ms/korak uz širok interval Q1–Q3 od 1,669 do 4,179. Sam skok ne dokazuje lošiji balans niti. Guided,128 je u zasebnom faznom prolazu imao medijane G2P 0,162 i advekcije 0,441 ms, iako je njegov ukupni medijan bio viši od static,128. Zato se konfiguracije rangiraju prema glavnom prolazu.

## Datoteke

- CMakeLists.txt uvodi opcionalni eksperiment u Release režimu openmp.
- include/LoopSchedule.hpp bira static ili runtime pri kompajliranju.
- src/FLIPSimulator.cpp i src/PressureSolver.cpp koriste isti izbor u postojećim petljama.
- src/Benchmark.cpp ispisuje očitanu strategiju, blok i stanje dinamičke promjene broja niti.
- scripts/benchmark-scheduling.py pokreće procese, provjerava rezultate i piše sirova mjerenja.
- scripts/scheduling_report.py provjerava potpunost serije, računa statistike i crta graf.
- docs/scheduling.md sadrži postupak, tumačenje i rezultate.
- benchmarks/scheduling/raw.csv i summary.csv sadrže ponavljanja i zbirne rezultate.
- benchmarks/scheduling/scheduling.png i scheduling.svg su rasterski i vektorski graf.
- build-scheduling i build-libgomp su lokalni direktoriji za CMake build, probne izlaze i zavisnosti. Ne ulaze u verzionisani izvorni kod.

