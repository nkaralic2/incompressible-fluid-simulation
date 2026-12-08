# Odbrana projekta – Incompressible Fluid Simulation

**PRS | Vodič za demonstraciju za laptopom**  
Osnova: ZIP (8), commit `638b5e478e5727c27e3495b58088e5d0f2561b79`. Sadržaj ZIP-a (6) i (8) je isti prema popisu i CRC vrijednostima fajlova. Objavljena mjerenja pripadaju commitovima navedenim u rezultatima, ne nužno ovom posljednjem commitu.

> Ovaj fajl stavi u **korijen repozitorija**, pored README.md. Relativni linkovi tada rade u VS Code Markdown Preview (`Ctrl+Shift+V`) i na GitHubu ako ga tamo dodaš. Plan je za približno 15–20 minuta; ako asistent prekida, odgovori pa nastavi. Rečenice pod „Govorim” su predloženi govor, ne tekst koji moraš učiti napamet.

## Redoslijed

1. [Uvod i demonstracija](#1-uvod-i-demonstracija)
2. [Algoritam](#2-algoritam)
3. [Profiliranje v0](#3-profiliranje-v0)
4. [Optimizacije v1 i v2](#4-optimizacije-v1-i-v2)
5. [Četiri režima i SIMD](#5-četiri-režima-i-simd)
6. [OpenMP](#6-openmp)
7. [Kako Python i C++ mjere](#7-kako-python-i-c-mjere)
8. [Demonstracija benchmarka i uProf-a](#8-demonstracija-benchmarka-i-uprof-a)
9. [Rezultati](#9-rezultati)
10. [Ispravnost i ograničenja](#10-ispravnost-i-ograničenja)
11. [Pitanja za odbranu](#11-pitanja-za-odbranu)
12. [Priprema laptopa](#12-priprema-laptopa)

## 1. Uvod i demonstracija

**Otvaram:** [README.md](README.md), zatim SFML viewer ako je već izgrađen.

**Govorim:** Naš projekat je 2D simulacija nestišljivog fluida korištenjem PIC/FLIP metode, MAC mreže i Jacobi solvera. Nakon prve prezentacije fokusirale smo se na profiliranje više verzija, optimizaciju sekvencijalnog koda, SIMD vektorizaciju i OpenMP paralelizaciju. Za svaku fazu analizirale smo performanse i provjeravale očuvanje rezultata.

```powershell
./build/fluid_viewer.exe
```

Pokažem dam-break scenario (vodena masa pada i širi se). Space pauzira, N pravi korak, R restartuje. Viewer je zaseban program; renderovanje ne ulazi u referentni benchmark. Ako SFML nije instaliran, ne trošim vrijeme na instalaciju tokom odbrane. [Upute za vizualizaciju](docs/metodologija.md#vizualizacija), [viewer kod](src/SFMLViewer.cpp).

## 2. Algoritam

**Otvaram:** [FLIPSimulator.cpp – `stepImpl`, `step`, `stepTimed`, linije 289–326](src/FLIPSimulator.cpp). U VS Code mogu koristiti Ctrl+G za odlazak na liniju.

**Govorim:** Čestice nose položaj i brzinu, dok mreža olakšava računanje pritiska i divergencije. Jedan vremenski korak ima pet mjerenih faza:

| Faza | Šta radi |
|---|---|
| P2G + mreža | Prenos brzina čestica na mrežu, označavanje ćelija, ekstrapolacija i čuvanje prethodnih brzina |
| Gravitacija | Primjena vanjske sile i graničnih uslova |
| Pressure solver | Jacobi proračun pritiska i korekcija brzina radi smanjenja divergencije |
| G2P | Prenos brzina s mreže na čestice, PIC/FLIP miješanje |
| Advekcija | RK2 ažuriranje položaja čestica |

MAC mreža: pritisak je u centru ćelije, u na vertikalnim ivicama, v na horizontalnim. PIC interpolira novu brzinu s mreže; FLIP dodaje promjenu mrežne brzine staroj brzini čestice. Miješanje kombinuje stabilnost PIC-a i manje numeričko prigušenje FLIP-a. RK2 koristi procjenu brzine na sredini koraka. [Grid.hpp](include/Grid.hpp), [Particle.hpp](include/Particle.hpp), [PressureSolver.cpp](src/PressureSolver.cpp).

## 3. Profiliranje v0

**Otvaram:** AMD uProf sesiju v0, Hot Functions i Thread Concurrency. Zatim [graf v0–v1](docs/slike/uprof-v0-v1-R2.png), [sirovi v0 izvještaj](profiles/R2/dan-4/v0-1/report.csv), [funkcije iste sesije](profiles/R2/dan-4/v0-1/hotspots-po-funkcijama.csv), [medijani v0](profiles/R2/dan-4/hotspots-v0-naive.csv).

**Govorim:** Koristile smo Hotspots analizu da ustanovimo gdje se troši CPU vrijeme. Na R2, u tri snimanja, PressureSolver::solve ima medijan udjela CPU uzoraka 46,65%. Zato smo prvo optimizovale solver. Interpolacije su također bile među najskupljim funkcijama. Profiler nam određuje kandidate, benchmark pokazuje koliko je program stvarno ubrzan.

CPU_TIME nije isto što i procenat zauzeća CPU-a ili ukupno proteklo vrijeme. Kod više niti CPU vrijeme se akumulira kroz niti. Relativni udio funkcije može porasti iako njeno apsolutno vrijeme pada. Rezultati pojedinačnih sesija mogu varirati; očekujemo slične zaključke, ne identične brojeve.

**Ako nema naziva funkcija:** [profile-uprof.ps1](scripts/profile-uprof.ps1) pravi kopiju bez simbola (`strip`), provjerava isti hash `.text` sekcije, profilira kopiju, a pomoću `nm -n -C --defined-only` originalnog binarnog fajla mapira adrese na najbliže prethodne simbole. [resolve-uprof.ps1](scripts/resolve-uprof.ps1) je ranija skripta. Ovo nije isto kao direktno razrješavanje simbola u GUI-u. Za nezavisnu provjeru koristi `addr2line` nad baš onim originalnim exe-om uz ispravnu adresu/bazu učitavanja; novo kompajliranje može promijeniti adrese. Ne tvrdim da je svaka historijska adresa nezavisno provjerena.

## 4. Optimizacije v1 i v2

**Otvaram:** [verzije.md](docs/verzije.md), [diff v0 → v1](https://github.com/nkaralic2/incompressible-fluid-simulation/compare/a1865ad...0f63305), [diff v1 → v2](https://github.com/nkaralic2/incompressible-fluid-simulation/compare/0f63305...7cfe8bc).

### v0 → v1

**Govorim:** U naivnoj verziji solver u svakoj Jacobi iteraciji obilazi mrežu i ponavlja provjere susjeda. U v1 unaprijed pripremamo listu aktivnih fluidnih ćelija, desnu stranu jednačine i broj nečvrstih susjeda. Rezidual provjeravamo svakih deset iteracija i na kraju. Tako uklanjamo redundantna računanja. U G2P ponovo koristimo indekse i težine interpolacije za stare i nove brzine, u ekstrapolaciji koristimo liste kandidata i postojeće bafere, a pri klasifikaciji ćelija koristimo `invDx` umjesto ponovljenih dijeljenja.

**Pokažem:** [PressureSolver.cpp](src/PressureSolver.cpp) `solve` (153), [FLIPSimulator.cpp](src/FLIPSimulator.cpp) `particleToGrid` (360), `extrapolateFaces` (455), `gridToParticle` (655). Ovo je trenutni kod, za tačan stari kod koristim diff.

Rezultat: 6,971 → 2,313 ms/korak (historijsko poređenje na R2). Novi hotspot je advekcija (47,23%). [v1 profil](profiles/R2/dan-4/hotspots-v1-sequential.csv).

### v1 → v2

**Govorim:** Uklonile smo ponovljeno računanje divergencije i smanjile dijagnostičke prolaze. Granične uslove sada direktno primjenjujemo uz vanjske zidove umjesto obilaska cijele mreže. Ova optimizacija vrijedi za naš scenario s vanjskim čvrstim okvirom. Jacobi algoritam između v1 i v2 ostaje isti.

**Pokažem:** [FLIPSimulator.cpp](src/FLIPSimulator.cpp) `applyBoundaryConditions` (598), `solvePressure` (645), `stepImpl` (289). Vrijeme 2,313 → 2,212 ms/korak. [v2 profil](profiles/R2/v2-sequential/hotspots-R2.csv): advekcija 51,48%.

## 5. Četiri režima i SIMD

**Otvaram:** [CMakeLists.txt](CMakeLists.txt), linije 22–38 i 109–135.

| Režim | OpenMP niti | Vektorizacija |
|---|---|---|
| sequential | 1 | isključena |
| simd | 1 | eksplicitna i automatska |
| openmp | 1, 2, 4, 8 | isključena |
| openmp-simd | 1, 2, 4, 8 | eksplicitna i automatska |

**Govorim:** Na istom izvornom kodu imamo četiri CMake konfiguracije. Sve koriste -O3 -march=native -ffp-contract=off, a razlikujemo ih po uključivanju niti i vektorizacije. Za sequential i openmp definišemo FLUID_DISABLE_SIMD i isključujemo GCC automatsku vektorizaciju zastavicama -fno-tree-loop-vectorize i -fno-tree-slp-vectorize. SIMD režim koristi -fopenmp-simd bez OpenMP runtime-a za niti. OpenMP režimi linkuju OpenMP biblioteku. Time izolujemo efekat režima, ne samo prisustvo jedne direktive.

SIMD = Single Instruction Multiple Data: jedna vektorska instrukcija obrađuje više podataka. Ne znači više niti. Npr. 16 bajtova može sadržavati četiri float vrijednosti. To ne znači da je cijeli program četiri puta brži.

**Pokažem:** [FLIPSimulator.cpp](src/FLIPSimulator.cpp) linije 388, 394 (normalizacija brzina), 605, 615 (granice), 694 (G2P), 766 (advekcija); [PressureSolver.cpp](src/PressureSolver.cpp) linije 116, 127, 266. Zatim [GCC SIMD izvještaj](benchmarks/R2/zavrsna-evaluacija/gcc-simd-R2.txt) i [GCC kombinovani izvještaj](benchmarks/R2/zavrsna-evaluacija/gcc-openmp-simd-R2.txt). Na primjer u izvještaju piše `src/PressureSolver.cpp:129:42: optimized: loop vectorized using 16 byte vectors and unroll factor 16`. Izvještaj je od mjerenog commita; brojevi linija mogu se razlikovati od aktuelnog koda.

**Govorim:** Direktive su implementacija, GCC izvještaj potvrđuje da je kompajler generisao vektorizovane petlje, a benchmark pokazuje efekat na brzinu. U AMD uProf-u mogu porediti CPU_TIME funkcija pri istom radu i, ako su dostupne, pogledati asemblerske instrukcije. Hotspots tabela sama ne dokazuje SIMD. SIMD verzija može imati jednu aktivnu računsku nit.

## 6. OpenMP

**Otvaram:** [FLIPSimulator.cpp](src/FLIPSimulator.cpp), `gridToParticle` (655, direktive 685/687), `updateParticlePositions` (718, direktive 757/759).

**Govorim:** OpenMP omogućava da više niti podijeli posao. G2P i RK2 advekcija pogodne su jer svaka iteracija obrađuje svoju česticu, a mrežu čita. `parallel for` raspoređuje iteracije među nitima, `schedule(static)` koristi unaprijed određenu raspodjelu, a `parallel for simd` kombinuje niti i vektorizaciju. Različite niti upisuju u različite čestice.

### Zašto nismo sve paralelizovale?

- P2G: više čestica može sabirati vrijednosti na istom licu mreže. Bez zaštite nastaje data race. `atomic` i privatne kopije mreže su isprobane, ali su bile sporije; promjena redoslijeda floating-point sabiranja utjecala je na kontrolne brojeve. Zadržana je serijska akumulacija. [Raniji eksperimenti](docs/arhiva/historijska-evaluacija.md#raniji-openmp-eksperimenti).
- Jacobi: unutar iteracije ćelije čitaju `pOld` i pišu u `pNew`, ali iduća iteracija zavisi od prethodne. Zato treba barijera. Paralelna grana koristi jedan tim kroz sve iteracije (`omp parallel` izvan iteracijske petlje), uz redukcije za provjeru konvergencije. [PressureSolver.cpp](src/PressureSolver.cpp), linije 153–290.

| Prag | Vrijednost | Posljedica |
|---|---:|---|
| Čestice | 4096 | G2P i advekcija na 64×64 (3225 čestica) ostaju na jednoj niti |
| Aktivne ćelije pritiska | 65536 | Jacobi sweep je serijski na svim trima glavnim mrežama, uz SIMD gdje je uključen |
| Ukupne ćelije mreže | 262144 | Odabrane mrežne petlje koriste niti tek na velikom ulazu |

**Govorim:** Pragovi služe da overhead ne poništi korist. Nismo dokazale da su optimalni za svaki procesor. Paralelni Jacobi je testiran na sintetičkoj mreži 384×384 sa 145924 aktivne ćelije, jedna i četiri niti daju identična polja. To je dokaz konzistentnosti, ne dokaz ubrzanja solvera. [Test velikog solvera](benchmarks/R2/zavrsna-evaluacija/jacobi-large.txt).

U uProf-u pokazujem Thread Concurrency Graph. `Thread Count` je broj evidentiranih softverskih niti, nije isto što i veličina OpenMP tima ili broj istovremeno aktivnih niti. Ako vidim 12 umjesto 8, ne tvrdim bez dokaza odakle su pomoćne niti. U [Benchmark.cpp](src/Benchmark.cpp) `benchmarkThreadCount()` provjerava stvarnu veličinu zasebno formiranog tima pomoću `omp_get_num_threads()`, izvan mjerenja; pragovi određuju koristi li ga pojedina faza.

## 7. Kako Python i C++ mjere

Ovo je posebno važno: **Python automatizuje, C++ mjeri, AMD uProf profilira.**

**Otvaram redom:**

1. [scripts/benchmark-modes.py](scripts/benchmark-modes.py), linija 14 `MODES`, linije 179–199: CMake konfiguracija, build i testovi. Python ne čita C++ kao tekst da bi sam odlučio šta optimizovati. CMake proslijedi opcije kompajleru, kompajler izgradi C++ kod u četiri exe fajla.
2. Ista skripta, linije 214–225: `subprocess.run` pokreće odgovarajući exe sa `--reference`, dimenzijama, ponavljanjima i `OMP_NUM_THREADS`. CSV putanje su izlazi tog pokretanja. Nema čitanja starih uProf sesija. `--version` je oznaka rezultata, nije prekidač koji aktivira optimizaciju.
3. [src/main.cpp](src/main.cpp) → [src/SimulatorApp.cpp](src/SimulatorApp.cpp), linije 122–142: obrada `--reference`, poziv `runReferenceBenchmark`. Ako koristimo `--compare`, [BenchmarkComparison.cpp](src/BenchmarkComparison.cpp) pokreće Python skriptu.
4. [src/Benchmark.cpp](src/Benchmark.cpp), `referenceConfig`, `benchmarkThreadCount`, `runReferenceBenchmark` (oko 181–284): ovo je stvarni mjerač ukupnog vremena. [include/Benchmark.hpp](include/Benchmark.hpp) definiše `std::chrono::steady_clock`.
5. [src/FLIPSimulator.cpp](src/FLIPSimulator.cpp), `step` → `stepImpl` izvršava sve faze. `stepTimed` mjeri pojedinačne faze u zasebnom prolazu. [BenchmarkRunner.cpp](src/BenchmarkRunner.cpp) sadrži i druge benchmark/pressure-study funkcije.

Ključni dio stvarnog C++ koda (izostavljeni detalji):

```cpp
FLIPSimulator sim(cfg);
sim.initialize();
sim.collectDiagnostics = false;
const auto start = Benchmark::now();
for (int s = 0; s < cfg.numSteps; ++s) {
    sim.currentStep = s;
    sim.step(cfg.dt);
}
const auto end = Benchmark::now();
runTimes.push_back(Benchmark::elapsedMs(start, end));
```

**Govorim:** Inicijalizacija je prije početka mjerenja, a kontrolni brojevi se računaju poslije završetka. Nema renderovanja ili pisanja kadrova. C++ računa vrijeme 200 koraka i medijan ponavljanja. Python učitava novi CSV, provjerava ulaz, broj niti i kontrolne brojeve, zatim računa medijan serija, ubrzanje i efikasnost. Faze mjerimo odvojeno kako dodatno očitavanje sata ne bi utjecalo na ukupno vrijeme.

[Python izračuni](scripts/benchmark-modes.py) – `summarize` (41), `summarize_phases` (65), validacija (224–254), zapis rezultata (261–268). Ovo objašnjava zašto su nova pokretanja stvarna mjerenja, a ne gotove tabele.

## 8. Demonstracija benchmarka i uProf-a

**Preduvjeti:** Git repozitorij (skripta poziva git; običan raspakovani ZIP nema .git), GCC/MSYS2 UCRT64, CMake, Ninja, Python 3 i odgovarajući libgomp. [Metodologija](docs/metodologija.md). Koristim stvarnu oznaku i CPU laptopa. Komande ispod su za R2; nisam ih iznova izvršavala na tvom Windows laptopu.

```powershell
$env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
./build/fluid_sim.exe --test
```

Kratko poređenje za demonstraciju (nov folder pri svakom pokretanju):

```powershell
py -3 scripts/benchmark-modes.py --machine R2 --cpu "AMD Ryzen 5 3500U" --sizes 128 --series 1 --repeats 1 --threads 1 4 8 --output output/odbrana-1
```

Kompletna matrica za pouzdana mjerenja:

```powershell
./build/fluid_sim.exe --compare --machine R2 --cpu "AMD Ryzen 5 3500U" --sizes 64 128 256
```

Prva komanda je kratka demonstracija, ne zamjena za punu metodologiju. Skripta pravi četiri build foldera, pokreće testove, studiju pritiska i benchmark. Izlazi: `reference-all.csv` (serije), `ponavljanja.csv` (svako ponavljanje), `summary.csv` (medijani i ubrzanja), `faze.csv` (vremena po fazama). Otvaram ih iz novog izlaznog direktorija, a ne iz arhive. Na odbrani imam i stare dokumentovane rezultate da ne čekam cijeli build.

### Ručno pokretanje samo jednog režima

Nakon što prethodna skripta izgradi exe fajlove:

```powershell
./output/odbrana-1/build-sequential/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version sequential --reference-csv output/odbrana-seq.csv
./output/odbrana-1/build-simd/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version simd --reference-csv output/odbrana-simd.csv
$env:OMP_DYNAMIC = "FALSE"
$env:OMP_NUM_THREADS = "8"
./output/odbrana-1/build-openmp/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version openmp --reference-csv output/odbrana-omp.csv
./output/odbrana-1/build-openmp-simd/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version openmp-simd --reference-csv output/odbrana-combined.csv
```

### AMD uProf: šta tačno otvaram

Za svaki build napravim zasebnu Hotspots sesiju. U GUI biram odgovarajući `fluid_sim.exe` iz njegovog build foldera, argumente `--reference --repeats 10`, radni direktorij s dostupnim DLL-ovima i za OpenMP podesim `OMP_NUM_THREADS` i `OMP_DYNAMIC=FALSE` u okruženju iz kojeg je program pokrenut. Iste postavke profila: 128×128 (referentni default), 200 koraka, 10 ponavljanja, CPU_TIME interval 10 ms prema dokumentaciji. Provjerim prijavljeni broj niti i izlaz. GUI opcije zavise od verzije; skripta je pouzdanija za ponavljanje dokumentovanog postupka.

```powershell
./scripts/profile-uprof.ps1 -Exe output/odbrana-1/build-sequential/fluid_sim.exe -OutputDirectory output/uprof-seq-1 -Threads 1 -Repeats 10
./scripts/profile-uprof.ps1 -Exe output/odbrana-1/build-simd/fluid_sim.exe -OutputDirectory output/uprof-simd-1 -Threads 1 -Repeats 10
./scripts/profile-uprof.ps1 -Exe output/odbrana-1/build-openmp/fluid_sim.exe -OutputDirectory output/uprof-omp-1 -Threads 4 -Repeats 10
./scripts/profile-uprof.ps1 -Exe output/odbrana-1/build-openmp-simd/fluid_sim.exe -OutputDirectory output/uprof-combined-1 -Threads 4 -Repeats 10
```

Ovo su predložene nove sesije, ne tvrdnja da su sva četiri takva profila već sačuvana. Historijski završni uProf profil je kombinovani režim s **4 niti**, dok najbolji medijan kontrolisanog benchmarka 128×128 ima **8 niti**. Ne miješam ih. U uProf-u pokazujem Hot Functions i Thread Concurrency; benchmark bez profilera koristim za ukupno ubrzanje. [uProf postavke](profiles/R2/zavrsna-evaluacija/postavke.csv), [izvorna sesija](profiles/R2/zavrsna-evaluacija/sesija-1-uprof.csv), [mapirane funkcije](profiles/R2/zavrsna-evaluacija/sesija-1-funkcije.csv), [medijani](profiles/R2/zavrsna-evaluacija/hotspots-R2.csv).

## 9. Rezultati

**Otvaram:** [rezultati.md](docs/rezultati.md), [graf skaliranja](docs/slike/skaliranje-R2.png), [sirove serije](benchmarks/R2/zavrsna-evaluacija/mjerenja-R2.csv), [sažeti rezultati](benchmarks/R2/zavrsna-evaluacija/skaliranje-R2.csv).

### Historijski razvoj na R2 (128×128)

| Verzija | ms/korak | Ubrzanje prema v0 |
|---|---:|---:|
| v0 | 6,971 | 1× |
| v1 | 2,313 | 3,01× |
| v2 | 2,212 | 3,15× |
| završna kombinovana, 4 niti | 1,497 | 4,66× |

**Govorim:** Historijski rezultat uključuje i promjene kompajlerskih opcija i dijagnostike (-O2 u prva tri reda, završni -O3, native, ffp-contract=off i OpenMP). Zato 4,66× ne pripisujemo samo OpenMP-u. [Historijski CSV](benchmarks/R2/zavrsna-evaluacija/historija-R2.csv).

### Kontrolisano poređenje na istom commitu fa61bb3

| Režim | Niti | 64×64 | 128×128 | 256×256 |
|---|---:|---:|---:|---:|
| Sequential | 1 | 0,554 | 2,269 | 10,050 |
| SIMD | 1 | 0,486 | 2,246 | 9,412 |
| OpenMP | 1 | 0,586 | 2,349 | 10,179 |
| OpenMP | 2 | 0,562 | 2,285 | 8,690 |
| OpenMP | 4 | 0,562 | 1,917 | 7,072 |
| OpenMP | 8 | 0,561 | 1,808 | 6,010 |
| OMP+SIMD | 1 | 0,531 | 2,170 | 9,983 |
| OMP+SIMD | 2 | 0,533 | 1,904 | 8,126 |
| OMP+SIMD | 4 | 0,544 | 1,613 | 6,437 |
| OMP+SIMD | 8 | 0,532 | 1,550 | 6,279 |

Sva vremena su ms/korak. Na 64×64 SIMD ima najniži medijan (1,14×), na 128×128 kombinovani režim s 8 niti (1,46×), na 256×256 OpenMP s 8 niti (1,67×). Rasponi nekih režima se preklapaju; najniži medijan nije dokaz statistički značajne razlike. SIMD samostalno na 128×128 daje oko 1% manje vremena, što je mali efekat. Na maloj mreži prag ne aktivira višestruke niti. Na većoj mreži ima više posla. Sekvencijalne faze i overhead ograničavaju skaliranje; memorijski efekti su mogući uzroci, ne dokazani bez dodatne analize.

Formule koje znam:

- Ubrzanje prema sequential: `Tseq / Topt = 2,269 / 1,550 = 1,46×` (31,7% manje vremena).
- Skaliranje prema istoj varijanti s jednom niti: `T1 / Tp = 2,170 / 1,550 = 1,40×`.
- Efikasnost: `S_p / p = 1,40 / 8 = 17,5%` (za 8 niti).

**Metodologija:** R2 Ryzen 5 3500U, 4 fizičke jezgre, 8 logičkih niti; Windows 10, GCC 16.2.0. 200 koraka, dt=1/60, seed 42, 100 Jacobi iteracija kao limit, 13137 čestica na 128×128. Tri serije po pet ponavljanja, medijan medijana. 10 konfiguracija × 3 mreže × 3 serije = 90 serija. Redoslijed se mijenja između serija. R1 ima ranije rezultate, ne cijelu završnu matricu. [Metodologija](docs/metodologija.md).

## 10. Ispravnost i ograničenja

**Otvaram:** [testovi](benchmarks/R2/zavrsna-evaluacija/testovi-R2.txt), [testni kod](tests/SimulatorTests.cpp), [SHA-256 kadrovi](benchmarks/R2/zavrsna-evaluacija/kadrovi-R2.csv), [Jacobi studija](benchmarks/R2/zavrsna-evaluacija/jacobi-R2.csv).

**Govorim:** Svih deset konfiguracija prošlo je 11/11 testova na dokumentovanom commitu e90b1cf. Kontrolni brojevi su isti u mjerenim serijama. Za odabrane konfiguracije na 128×128 i 256×256 provjerile smo identičnost svih 11 CSV kadrova s položajima i brzinama. SHA-256 provjerava sadržaj fajla; identičnost ne znači savršenu fizičku tačnost.

Divergencija je neto protok kroz ćeliju; za nestišljivost želimo približno nulu. Rezidual je odstupanje od jednačine. Jacobi koristi stare pritiske susjeda za nove pritiske, zatim zamijeni bafere. U studiji pritiska limit 100, 200 i 400 daje na koraku 80 maksimalnu divergenciju 0,225625; 0,023414; 0,002408. Na koraku 1 ni 400 iteracija ne postiže toleranciju. Na koracima 80 i 200 uz limit 400 konvergira nakon 300. Benchmark koristi 100 radi uporedivosti; ne tvrdimo da uvijek konvergira.

**Preostala ograničenja:** glavne mreže ne aktiviraju paralelni Jacobi sweep; njegovo ubrzanje na većoj aktivnoj mreži nije dokumentovano glavnom matricom. U ZIP-u nema završnog sačuvanog `faze.csv` iz novog mehanizma mjerenja po fazama; mogu ga generisati. Profiliranje zasebnih SIMD i OpenMP režima je korisna dodatna demonstracija, ne tvrdimo da su svi već dokumentovani. Ukupno historijsko ubrzanje nije čisto ubrzanje algoritma. Ovo su stvari koje iskreno navedemo ako asistent pita.

## 11. Pitanja za odbranu

| Pitanje | Kratak odgovor |
|---|---|
| Šta je profiler? | Alat koji analizira izvršavanje i otkriva uska grla. |
| Šta je benchmark? | Kontrolisan eksperiment kojim mjerimo vrijeme izvršavanja. |
| Zašto advekcija ima veći procenat nakon optimizacije? | Procenat je relativan; ostale faze mogu biti više ubrzane. |
| Zašto uProf daje različite rezultate? | Sampling, takt, temperatura, OS i pozadinski procesi; zato ponavljamo. |
| Šta je SIMD? | Jedna instrukcija nad više podataka. |
| Šta je OpenMP? | API za paralelizaciju direktivama, runtime funkcijama i varijablama okruženja; podržava i SIMD. |
| Kako dokazuješ SIMD? | Direktive + GCC izvještaj + benchmark efekat; uProf po potrebi assembly. |
| Kako dokazuješ niti? | OpenMP direktive, provjeren tim, concurrency graf i skaliranje. |
| Zašto Python? | Automatizuje build, pokretanje, prikupljanje i statistiku. C++ mjeri. |
| Zašto medijan? | Manje osjetljiv na ekstremna odstupanja. |
| Šta je race condition/data race? | Konfliktni pristupi zajedničkoj memoriji bez pravilne sinhronizacije; P2G ima rizik. |
| Šta je atomic? | Atomski pristup/izmjena zajedničke vrijednosti, uz dodatni trošak. |
| Šta je barrier? | Niti čekaju da sve stignu do tačke sinhronizacije. |
| Šta je reduction? | Kombinuje lokalne rezultate niti u zajednički rezultat, npr. maksimum reziduala. |
| Zašto schedule(static)? | Manji trošak raspodjele kada su iteracije približno slične. |
| Amdahlov zakon? | Sekvencijalni dio ograničava ukupno ubrzanje: S(p)=1/((1-f)+f/p), idealizovano bez overheada. |
| Zašto osam niti nije osam puta brže? | Četiri fizičke jezgre, serijske faze, overhead i dijeljeni resursi. |
| Zašto SIMD + OMP nije uvijek najbrži? | Efekti zavise od ulaza, dijeljenih resursa i vektorizovanih petlji; mjerenja su kriterij. |
| Zašto P2G ostaje serijski? | Paralelne probe bile sporije i mijenjale redoslijed sabiranja. |
| Zašto Jacobi nije paralelan na 128×128? | Broj aktivnih ćelija ne prelazi 65536; sinhronizacija je bila skupa. |
| Šta je seed 42? | Fiksna početna vrijednost generatora za ponovljive početne uslove. |
| Zašto bez renderovanja? | Mjerimo algoritam, a ne grafički prikaz. |
| Je li 4,66× samo OpenMP? | Ne, historijsko ukupno ubrzanje; kontrolisano 1,46× na 128×128. |
| Je li solver uvijek konvergirao? | Ne; 100 je limit za uporediv benchmark, studija pokazuje utjecaj limita. |
| Šta dalje optimizovati? | Advekciju kao dominantni hotspot; izmjeriti faze i paralelni Jacobi na dovoljno velikoj mreži. |

## 12. Priprema laptopa

- [ ] Otvoriti ovaj MD u preview-u, README, verzije, rezultate i CMake.
- [ ] Otvoriti FLIPSimulator.cpp, PressureSolver.cpp, Benchmark.cpp, benchmark-modes.py i GCC izvještaje.
- [ ] Pripremiti uProf sesije v0, v1, v2 i završnu, te po mogućnosti nove odvojene SIMD/OMP sesije.
- [ ] Provjeriti `--test`, kratki benchmark i viewer na laptopu za odbranu.
- [ ] Sačuvati nove izlazne CSV fajlove uključujući faze.csv, ako pokrenem novu evaluaciju.
- [ ] Imati lokalne kopije svih rezultata, ne zavisiti od interneta.
- [ ] Znati osnovne brojeve: 46,65% solver v0; 47,23% advekcija v1; 51,48% v2; 55,58% završni profil (4 niti); 6,971 → 2,313 → 2,212 → 1,497 ms historijski; 2,269 → 1,550 ms kontrolisano (8 niti).

**Završna rečenica:** Profiliranjem smo pronašle uska grla, optimizovale sekvencijalni algoritam, implementirale vektorizaciju i paralelizaciju, te kontrolisanim mjerenjima pokazale zavisnost ubrzanja od veličine problema i broja niti. Na referentnoj mreži ostvarile smo 1,46× ubrzanje na istom kodu, uz očuvanje rezultata u testiranim konfiguracijama.

**Granica ovog vodiča:** temelji se na pregledu koda i dokumentovanih rezultata ZIP-a (8); nova mjerenja i uProf GUI nisu pokrenuti pri izradi vodiča. Prije odbrane provjeriti lokalne putanje, dostupnost alata i komande. GitHub diff linkovi preuzeti su iz projektne dokumentacije; lokalni linkovi vode na fajlove iz ZIP-a.
