# Validacija sekvencijalnog v2 i mjerenja Dana 5

> Historijski zapis. Aktuelni postupak i rezultati su u [dokumentaciji projekta](../README.md).

## Validacija v2

Build iz tačnog commita `7cfe8bcee18216dd275fbbdc0bc177c092c7ba2a` koristi `RelWithDebInfo` i GCC 16.2.0, uz `USE_OPENMP=OFF`, `USE_NATIVE=OFF` i `USE_GPROF=OFF`. Izgradili su se simulator i SFML vizualizator. Simulator je prošao 11/11 testova. U pet pokretanja `--reference` kontrolni brojevi su stabilni i identični v0 i v1. Vrijednosti su `prosj_x=1.821539885`, `prosj_y=0.077361223` i `kineticka_energija=507.133683767`.

Poređenje SHA-256 sažetaka nad cijelim CSV-om potvrđuje iste položaje i brzine čestica na `v0-naive`, `v1-sequential` i `v2-sequential`. Identično je svih 11 kadrova na mreži 128×128 za 200 koraka i svih pet kadrova na 96×64 za 80 koraka. Kadrovi su zapisivani u intervalu od 20 koraka, uz posljednji korak. [Provjera kadrova](../../benchmarks/R2/dan-5/v2-kadrovi-sha256.csv)

![Položaji čestica na v1 i v2](../slike/v1-v2-poredjenje-kadrova.png)

## Metoda mjerenja na R2

R2 je AMD Ryzen 5 3500U, 4 fizička jezgra i 8 logičkih niti, Windows 10 Pro 22H2. Računar je bio na punjaču, s planom napajanja Balanced. Korišten je GCC 16.2.0 iz MSYS2 UCRT64. Buildovi s OpenMP-om koriste GNU libgomp za UCRT64, paket 16.2.0-7.

Mjerenje koristi referentni slučaj projekta na mreži 128×128, s 13 137 čestica, 200 koraka, seedom 42, vremenskim korakom 1/60 s i ograničenjem solvera od 100 iteracija. Sve varijante imaju iste postavke `-std=c++17 -O3 -g -DNDEBUG -fno-omit-frame-pointer -march=native -ffp-contract=off`. U mjereni interval ulaze samo koraci simulacije. Dijagnostika divergencije za ispis je isključena na svim buildovima. Za v2 je `sim.collectDiagnostics = false` dodano samo u privremenu mjernu kopiju `Benchmark.cpp`, odmah nakon `sim.initialize()` u referentnom benchmarku. Verifikacija v2 iznad pokrenuta je na izvornom commitu.

- **`v2-sequential`** koristi fiziku commita `7cfe8bc` i predstavlja sekvencijalnu bazu. Automatska vektorizacija isključena je opcijama `-fno-tree-loop-vectorize -fno-tree-slp-vectorize`.
- **`final-sequential`** je sekvencijalna kontrola na završnom kodu `5e29db4` s istim opcijama bez vektorizacije. Služi za izolovanje efekta SIMD-a i OpenMP-a od razlika između commitova.
- **`final-simd`** koristi `-fopenmp-simd` uz GCC automatsku vektorizaciju. Izvršava se na jednoj niti i nema zavisnost od libgomp.
- **`final-omp`** koristi `-fopenmp -DUSE_OPENMP` i oba prekidača za isključenje automatske vektorizacije. U privremenoj kopiji datoteka `Grid.cpp`, `FLIPSimulator.cpp` i `PressureSolver.cpp` uklonjene su samostalne direktive `omp simd` i riječ `simd` iz kombinovanih OpenMP direktiva. Svaka postojeća raspodjela rada na niti i svi proračuni zadržani su.
- **`final-omp-simd`** koristi završni kod s `-fopenmp -DUSE_OPENMP` i GCC vektorizacijom. U oba OpenMP builda provjerene su postavke `OMP_NUM_THREADS=1, 2, 4, 8` uz `OMP_DYNAMIC=FALSE`. Dodijeljeni broj niti odnosi se na faze kojima kod uključuje paralelni rad. Na 128×128 Jacobi solver ostaje na jednoj niti prema pragu u završnom kodu.

Za svaki build provjerena je prisutnost libgomp u tabeli uvezenih biblioteka. GCC izvještaj `-fopt-info-vec-optimized` potvrđuje vektorizovane petlje u SIMD i kombinovanom buildu. Tri preostala builda nisu imala prijavljenu vektorizaciju petlji u izvornim fajlovima projekta.

Mjerene su tri serije po konfiguraciji, s pet ponavljanja u svakoj i promijenjenim redoslijedom između serija. U [CSV-u računara R2](../../benchmarks/R2/dan-5/R2-ryzen-3500u-mjerenja.csv) svaki red predstavlja jednu seriju. Kolona `ukupno_ms` je medijan pet pokretanja, a `min_ukupno_ms` i `max_ukupno_ms` čuvaju raspon pokretanja unutar te serije. `ms_po_koraku` je medijan serije podijeljen s brojem koraka. Za poređenje se koristi medijan i raspon tri serije. Provjerene su sve postavke na računaru R2. Istu proceduru na drugom računaru treba zapisati u njegov zaseban CSV.

## Rezultati na računaru R2

Sva vremena su izražena u ms po koraku. Ubrzanje je odnos medijana sekvencijalne kontrole na završnom commitu i medijana posmatrane konfiguracije. Za poređenje skaliranja unutar OpenMP varijante koristi se njeno vrijeme na jednoj niti.

| Build | Commit | Niti | Medijan | Raspon tri serije | Ubrzanje prema završnom sekvencijalnom buildu |
|---|---|---:|---:|---:|---:|
| `v2-sequential` | `7cfe8bc` | 1 | 3.296 | 2.673–3.496 | 0.80× |
| `final-sequential` | `5e29db4` | 1 | 2.636 | 2.543–2.908 | 1.00× |
| `final-simd` | `5e29db4` | 1 | 2.403 | 2.181–2.482 | 1.10× |
| `final-omp` | `5e29db4` | 1 | 2.548 | 2.447–3.044 | 1.03× |
| `final-omp` | `5e29db4` | 2 | 2.461 | 2.191–2.795 | 1.07× |
| `final-omp` | `5e29db4` | 4 | 2.054 | 1.732–2.422 | 1.28× |
| `final-omp` | `5e29db4` | 8 | 1.786 | 1.779–2.488 | 1.48× |
| `final-omp-simd` | `5e29db4` | 1 | 2.694 | 2.288–3.646 | 0.98× |
| `final-omp-simd` | `5e29db4` | 2 | 2.132 | 2.122–2.338 | 1.24× |
| `final-omp-simd` | `5e29db4` | 4 | 2.032 | 2.000–2.234 | 1.30× |
| `final-omp-simd` | `5e29db4` | 8 | 1.788 | 1.564–1.897 | 1.47× |

Na jednoj niti SIMD spušta medijan sa **2.636 na 2.403 ms/korak** na završnom kodu. To je **1.10×** ubrzanje sekvencijalnog builda.

OpenMP bez SIMD-a s osam niti postiže **1.786 ms/korak**. To je **1.43×** ubrzanje u odnosu na jednu nit tog builda. Kombinacija s osam niti postiže **1.788 ms/korak**, odnosno **1.51×** prema jednoj niti kombinovanog builda i **1.34×** prema SIMD buildu bez OpenMP-a.

Medijani OpenMP i kombinovanog builda na osam niti praktično su jednaki, a rasponi serija se preklapaju. Rezultati zato ne potvrđuju dodatnu korist SIMD-a povrh OpenMP-a na osam niti. Tabela opisuje ovaj referentni ulaz i računar R2.

Svih 11 konfiguracija prošlo je 11/11 testova. Sve 33 mjerne serije zadržale su identične kontrolne brojeve. Na referentnoj mreži svih 11 CSV kadrova u svakoj konfiguraciji ima isti SHA-256 sažetak kao sekvencijalni v2.

## Dokazi i ponavljanje

- [Izvorna referentna provjera taga v2](../../benchmarks/R2/dan-5/v2-izvorna-validacija-R2.csv) koristi originalni benchmark commita `7cfe8bc` i postavke za validaciju navedene iznad. Vrijeme iz ovog prolaza je provjera izvorne verzije. Tabela Dana 5 koristi izjednačene postavke builda i dijagnostike.
- [GCC izvještaj za SIMD](../../benchmarks/R2/dan-5/R2-gcc-vektorizacija-simd.txt) i [GCC izvještaj za kombinaciju](../../benchmarks/R2/dan-5/R2-gcc-vektorizacija-omp-simd.txt) čuvaju zapise za izvorne fajlove simulatora.
- Build obuhvata `src/main.cpp`, `src/Grid.cpp`, `src/FLIPSimulator.cpp`, `src/PressureSolver.cpp` i `src/Benchmark.cpp`, uz `-I include`. Za OpenMP build treba koristiti pripadajući GCC OpenMP runtime. Svaka mjerna serija pokreće `fluid_sim.exe --reference --version <oznaka> --repeats 5` iz praznog radnog direktorija.
