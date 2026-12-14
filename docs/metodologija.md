# Metodologija i ponavljanje mjerenja

Ovdje su komande i postavke za ponavljanje [završne evaluacije](rezultati.md). Objavljeni rezultati navode commit iz kojeg je napravljen svaki build.

## Build i pokretanje

Za simulator su potrebni CMake, Ninja i C++17 kompajler. Koristi GCC ili Clang s GNU komandnom linijom za četiri benchmark režima. Na Windowsu su mjerenja izvedena s GCC-om i odgovarajućim `libgomp` iz MSYS2 UCRT64. Komande za običan build su u [glavnom README-u](../README.md#pokretanje).

Zadani build `RelWithDebInfo` s GCC-om koristi `-O2 -g -DNDEBUG -fno-omit-frame-pointer`. Eksplicitni režimi koriste `RelWithDebInfo` uz `-O3 -march=native -ffp-contract=off`. Svaki režim gradi se u zasebnom direktoriju.

| `FLUID_BENCHMARK_MODE` | Niti | Vektorizacija |
|---|---|---|
| `sequential` | Jedna | SIMD direktive i automatska vektorizacija isključene |
| `simd` | Jedna | `-fopenmp-simd` i automatska vektorizacija |
| `openmp` | `OMP_NUM_THREADS` | SIMD direktive i automatska vektorizacija isključene |
| `openmp-simd` | `OMP_NUM_THREADS` | OpenMP, SIMD direktive i automatska vektorizacija |

Prazan `FLUID_BENCHMARK_MODE` ostavlja redovne opcije `USE_OPENMP`, `USE_NATIVE` i `USE_GPROF`, koje su podrazumijevano isključene. [CMake konfiguracija](../CMakeLists.txt)

## Računari

| Oznaka | Procesor | Sistem | Kompajler iz zapisa | Postavka napajanja |
|---|---|---|---|---|
| R1 | AMD Ryzen 5 5500H | Windows 11 | GCC 16.2.0, MSYS2 UCRT64 | Best performance |
| R2 | AMD Ryzen 5 3500U, 4 jezgre / 8 logičkih niti | Windows 10 | GCC 16.2.0, MSYS2 UCRT64 | Balanced, na punjaču |

Završno skaliranje mjerilo se na R2. R1 ima ranija referentna mjerenja i uProf profil v0. Ubrzanje se računa unutar istog računara uz dokumentovane postavke. Za novu seriju zabilježi CPU, sistem, kompajler, commit, režim, ulaz i napajanje. [Raniji zapis o računarima](arhiva/profiliranje-i-specifikacije.md#2-specifikacije-računara)

## Sva mjerenja jednom komandom

Izgradi simulator i pokreni iz korijena Git repozitorija. Na Windowsu koristi UCRT64 kompajler i Ninja, te GCC OpenMP runtime iz paketa `mingw-w64-ucrt-x86_64-libgomp`.

```powershell
$env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
./build/fluid_sim.exe --compare --machine R2 --cpu "AMD Ryzen 5 3500U" --sizes 64 128 256
```

Na Linuxu koristi `./build/fluid_sim`. Bez `--sizes`, poređenje iz simulatora mjeri samo mrežu 128×128. Svaki poziv koristi novi `output/compare-…` direktorij, a opcija `--output` omogućava da zadaš svoju putanju. Ako je pripadajući UCRT64 `libgomp` raspakovan zasebno, `--openmp-root` prima direktorij koji sadrži njegove `bin` i `lib` poddirektorije.

`src/main.cpp` samo pokreće aplikaciju. Opcije se biraju u `SimulatorApp.cpp`, a mjerenje po fazama i studija pritiska su u `BenchmarkRunner.cpp`. `--compare` iz C++ programa pokreće postojeću Python skriptu koja gradi četiri zasebna režima i sabira rezultate. Skriptu i dalje možeš pokrenuti direktno s `py -3 scripts/benchmark-modes.py` na Windowsu ili `python3 scripts/benchmark-modes.py` na Linuxu.

Skripta gradi režime, pokreće testove i mjeri 64×64, 128×128 i 256×256. Referentni ulaz ima seed 42, 200 koraka, vremenski korak 1/60 s i najviše 100 Jacobi iteracija. Na 128×128 ima 13 137 čestica. OpenMP režimi koriste 1, 2, 4 i 8 niti uz `OMP_DYNAMIC=FALSE`. Mjeri se samo petlja simulacije, bez inicijalizacije, renderovanja, pisanja kadrova i dijagnostičkih redukcija. Redoslijed konfiguracija se mijenja između tri serije.

- **`reference-all.csv`** u izlaznom direktoriju ima po jedan red za svaku seriju. Jedna serija sadrži pet ponavljanja i bilježi njihov medijan i raspon.
- **`summary.csv`** sažima tri medijana po konfiguraciji. Ubrzanje prema sekvencijalnom režimu je `T_sekv / T_režim` za istu mrežu. Skaliranje unutar OpenMP režima je `T_1 / T_p`, a efikasnost `(T_1 / T_p) / p`.
- **`ponavljanja.csv`** bilježi ukupno vrijeme i vrijeme po koraku svakog referentnog ponavljanja. Za isti red s oznakom ponavljanja fazna vremena dolaze iz zasebnog prolaza.
- **`faze.csv`** sažima vrijeme po koraku i ubrzanje svake faze prema istoj fazi sekvencijalnog režima. Za svaku fazu računa se medijan ponavljanja po seriji, pa medijan tih serija.
- **`thread-scaling-128-128.png`** prikazuje vrijeme izvršavanja i ubrzanje za fiksnu mrežu 128×128, odnosno fiksnih 13 137 čestica; kratak tekstualni sažetak je u `thread-scaling-128-128-analiza.txt`. Mrežu za graf mijenja `--fixed-grid`, a ta veličina mora biti navedena i u `--sizes`.
- **`pressure-study.csv`** sadrži divergenciju i rezidual za različite limite iteracija nad istim ulaznim stanjem pritisne projekcije.

Skripta prvo ispisuje svako ponavljanje (`P1`, `P2` itd.) u ms po koraku, uz medijan, minimum i maksimum serije. Na kraju u terminalu ispisuje ukupni pregled i tabelu **VRIJEME PO FAZAMA**. Svaka ćelija fazne tabele prikazuje medijan u ms po koraku i ubrzanje prema istoj fazi sekvencijalnog režima na toj mreži.

Faze se mjere u odvojenim prolazima tako da očitavanje sata po fazama ne ulazi u ukupna referentna vremena. Oba prolaza koriste isti korak simulatora, ulaz i postavke te se provjeravaju kontrolni brojevi. P2G obuhvata transfer s čestica na mrežu, označavanje ćelija, ekstrapolaciju i snimanje brzina. Gravitacija i projekcija pritiska uključuju svoje granične uslove, a odvojeno se mjere G2P i advekcija.

Skripta provjerava da svaka serija ima očekivanu veličinu mreže, broj niti i kontrolne vrijednosti. Prijavljeni broj niti je veličina zasebno izmjerenog OpenMP tima. Pragovi u simulatoru određuju koje faze koriste taj tim. Verzije i rezultati vezani su za odgovarajuće commitove u [završnoj evaluaciji](rezultati.md).

`fluid_sim --reference` mjeri jedan izgrađeni režim. Skripta pokreće tu komandu za sve konfiguracije i poredi izlaze. `fluid_viewer` služi za prikaz i pokreće se kao zaseban program.

## Ručna provjera rezultata

```powershell
./build/fluid_sim.exe --test
./build/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version provjera --reference-csv output/provjera.csv
./build/fluid_sim.exe --pressure-study output/pressure-study.csv
```

Na Linuxu je naziv izvršnog fajla `./build/fluid_sim`. `--reference-csv` odvaja nova ručna pokretanja od historijskih mjerenja. Uz `--reference-details output/ponavljanja.csv` isti poziv za taj build sprema i vremena pojedinačnih ponavljanja i faza. `--timed` i `--benchmark` imaju vlastite CSV izlaze s podacima po koraku.

Kontrolne brojeve uporedi s [referentnim vrijednostima](rezultati.md#ispravnost-i-numerička-tačnost). Za poređenje položaja i brzina koristi isti ulaz i isti interval ispisa pa uporedi SHA-256 istog CSV kadra između buildova. Na Windowsu možeš koristiti `Get-FileHash -Algorithm SHA256`, a na Linuxu `sha256sum`.

## AMD uProf

Na R2 je završni profil prikupljen s AMD uProf CLI 5.3.521.0 u režimu Hotspots. Snimanje zadržava izvorni izvršni fajl za mapiranje simbola i provjerava da pripremljena kopija ima isti mašinski kod. Pokreni nakon benchmark builda, iz korijena projekta i s dostupnim UCRT64 DLL-ovima.

```powershell
./scripts/profile-uprof.ps1 -Exe output/bench-R2/build-openmp-simd/fluid_sim.exe `
  -OutputDirectory output/uprof-R2-sesija-1 -Threads 4 -Repeats 10
```

Za svaku sesiju koristi novi izlazni direktorij. Skripta ostavlja lokalnu sesiju u `capture/` i izvozi uProf izvještaj i tabelu funkcija. Sačuvani dokazi u repozitoriju su [izvozi profila R2](../profiles/R2/zavrsna-evaluacija/). Udio `CPU_TIME` prikazuje raspodjelu CPU uzoraka kroz niti. Brzinu simulacije čitaj iz benchmarka izvan profilera. U ranijoj provjeri na R1 `gprof` je vratio prazan profil. [Zapis provjere na R1](arhiva/profiliranje-i-specifikacije.md#3-zapisnik-provjere-na-r1-dan-1-29112026)

## Vizualizacija

CMake gradi `fluid_viewer` ako pronađe SFML 3. Na MSYS2 UCRT64 koristi paket `mingw-w64-ucrt-x86_64-sfml`. Na Windowsu pokreni `./build/fluid_viewer.exe`, a na Linuxu `./build/fluid_viewer`. Kontrole su `Space` za pauzu, `N` za korak, `R` za restart, `D` za prikaz čestica i `Escape` za izlaz.

Za CSV vizualizaciju koristi Python s NumPy i Matplotlib paketima.

```powershell
./build/fluid_sim.exe --nx 64 --ny 64 --steps 100 --output-interval 10 --output-dir output/kadrovi
python visualization/visualize.py --dir output/kadrovi --frame 80 --save output/kadar.png
```
