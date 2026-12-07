# 2D PIC/FLIP simulacija fluida

2D simulacija nekompresibilnog fluida u C++17. Projekat koristi PIC/FLIP metodu, MAC mrežu i Jacobi pressure solver za dam-break scenario. Serijski build je podrazumijevan; OpenMP paralelizacija i SIMD se uključuju opcijama.

## Funkcionalnosti

- 2D MAC staggered grid sa `u`, `v` i pressure poljima
- Particle-to-grid i grid-to-particle transfer
- PIC/FLIP blending, gravitacija i pressure projection
- RK2 advekcija i granični uslovi posude
- Adaptive Jacobi solver sa Poisson residual mjerenjem
- Fluid-air velocity extrapolation
- Validacija ulaznih parametara
- CTest correctness testovi i sekvencijalni benchmarki
- Referentni benchmark (`--reference`) sa fiksnim seedom i kontrolnim brojevima
- SFML real-time viewer sa smooth water renderingom
- Python/Matplotlib alat za CSV analizu i animacije

Serijska i OpenMP varijanta koriste iste izvorne fajlove. OpenMP direktive u simulaciji i solveru aktiviraju se opcijom `USE_OPENMP`; bez nje se petlje izvršavaju serijski. Male mreže i skupovi čestica automatski ostaju serijski kad trošak pokretanja niti nadmašuje korist, a Jacobi pressure solver se paralelizuje tek za dovoljno veliki broj aktivnih ćelija zbog barijere u svakoj iteraciji. G2P i advekcija paralelizovani su po česticama uz SIMD. Rubne zone gravitacije, divergencije i pressure-gradient korekcije odvojene su od unutrašnjih petlji. `particleToGrid` ostaje serijski zbog scatter upisa u zajedničke grid ćelije. Referentni i per-phase benchmark isključuju dijagnostičke redukcije iz mjerenog dijela. CUDA nije uključena.

## Struktura

```text
include/                 C++ header fajlovi
src/                     simulacija, solver, benchmark i SFML viewer
shaders/water.frag       GLSL shader za vodu
visualization/           Python/Matplotlib vizualizacija
benchmarks/              benchmark CSV rezultati
scripts/                 pomoćne skripte (resolve-uprof.ps1 za AMD uProf)
docs/                    dokumentacija i analiza performansi
CMakeLists.txt           CMake konfiguracija
```

## Potrebni alati

- C++17 compiler
- CMake 3.16 ili noviji
- SFML 3 za real-time viewer
- Python, NumPy i Matplotlib za CSV vizualizaciju

Na Windowsu se koristi MSYS2 UCRT64 toolchain. SFML paket je:

```text
mingw-w64-ucrt-x86_64-sfml
```

## Kompajliranje na Windowsu

```powershell
$env:Path = "C:/msys64/ucrt64/bin;C:/msys64/usr/bin;C:/Program Files/CMake/bin;" + $env:Path

cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER="C:/msys64/ucrt64/bin/g++.exe" `
  -DCMAKE_MAKE_PROGRAM="C:/msys64/ucrt64/bin/mingw32-make.exe" `
  -DCMAKE_PREFIX_PATH="C:/msys64/ucrt64"

cmake --build build --parallel 2
```

Zadani build je `RelWithDebInfo` (`-O2 -g -DNDEBUG -fno-omit-frame-pointer`), pa nije potrebno zadavati `-DCMAKE_BUILD_TYPE`. U ispisu konfiguracije treba pisati `Build type: RelWithDebInfo`. Ako se `-DCMAKE_BUILD_TYPE` ipak zada, zadana vrijednost se pregazi, pa se mjerenja i profiliranje ne bi radili na istom buildu kao kod ostalih članova tima.

Ako SFML nije pronađen, CMake i dalje može izgraditi `fluid_sim`, ali neće kreirati `fluid_viewer` target.

## CMake opcije

Sve opcije su isključene po zadanom. Uključuju se pri konfiguraciji, npr. `-DUSE_OPENMP=ON`, a `build` folder je najbolje obrisati pri promjeni opcija.

| Opcija | Šta radi | Napomena |
|---|---|---|
| `USE_OPENMP` | Povezuje OpenMP i aktivira `#pragma omp` direktive | Isključeno po zadanom. Sa `OMP_NUM_THREADS=1` izvršava se s jednom niti; za čisti serijski build ostavi `USE_OPENMP=OFF`. |
| `USE_NATIVE` | Dodaje `-O3 -march=native -ffp-contract=off` za GCC/Clang | Isključeno po zadanom. Target-specifična optimizacija za lokalni CPU; FMA kontrakcija je isključena da bi kontrolni brojevi ostali stabilni. |
| `USE_GPROF` | Dodaje `-pg` | Sama opcija nije testirana. Ručni `-pg` build na MinGW-u daje prazan gprof profil, pa se za profiliranje koristi AMD uProf (vidi `docs/04-Performansa-Evaluacija/01-Profiliranje-i-specifikacije.md`). |

Za OpenMP build koristi odvojen build folder kako bi serijska konfiguracija ostala sačuvana:

```powershell
cmake -S . -B build-openmp -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER="C:\msys64\ucrt64\bin\g++.exe" `
  -DCMAKE_MAKE_PROGRAM="C:\msys64\ucrt64\bin\mingw32-make.exe" `
  -DCMAKE_PREFIX_PATH="C:\msys64\ucrt64" `
  -DUSE_OPENMP=ON -DUSE_NATIVE=ON
cmake --build build-openmp --parallel 2

$env:OMP_NUM_THREADS = "4"
.\build-openmp\fluid_sim.exe --no-output --steps 200 --seed 42
```

Postavi `OMP_NUM_THREADS` na `1`, `2`, `4` ili `8` za broj niti. Promjena broja niti ne zahtijeva ponovno kompajliranje. Za istovremeno pokretanje serijskog slučaja koristi serijski build (`USE_OPENMP=OFF`) ili postavi `OMP_NUM_THREADS=1` u OpenMP buildu.

## Testovi

```powershell
./build/fluid_sim.exe --test
ctest --test-dir build --output-on-failure
```

Očekuje se 11/11. Testovi provjeravaju broj i raspodjelu čestica, granice posude, gravitaciju, divergenciju, Poisson residual, stabilnost na više rezolucija, determinističnost, PIC/FLIP blending, validaciju konfiguracije i čišćenje starih CSV frameova.

## SFML real-time viewer

Viewer je odvojen od simulacionog i benchmark koda. Podrazumijevano koristi 64x64 grid radi interaktivne brzine.

```powershell
$env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
./build/fluid_viewer.exe
```

Kontrole:

- `Space`: pauza/nastavak
- `N`: jedan simulacioni korak
- `R`: restart simulacije
- `D`: particle debug overlay
- `Escape`: zatvaranje prozora

Smooth water renderer koristi particle density field, boundary-aware splatting, connected-component filtering, morphological cleanup, marching-squares površinu i GLSL shader sa dubinskom bojom, osvjetljenjem, specular highlightom i blagom 2D screen-space refrakcijom.

Shader kretanje prati simulacijske podatke; wall-clock vrijeme ne pomjera vodu. Zbog toga se detalji zaustavljaju kada je simulacija pauzirana i resetuju sa simulacijom. Refleksija i refrakcija su 2D aproksimacije jer nema 3D geometrije.

Profiliranje viewer-a:

```powershell
./build/fluid_viewer.exe --profile-seconds 5
./build/fluid_viewer.exe --rebuild-surface-every-frame --profile-seconds 5
```

Surface rekonstrukcija i upload density/velocity tekstura rade se samo kada se promijeni simulacijski korak ili veličina prozora. Render vrijeme nije dio sekvencijalnog benchmarka.

## Serijska simulacija

Headless 64x64 simulacija:

```powershell
./build/fluid_sim.exe --nx 64 --ny 64 --steps 100 --no-output
```

Simulacija sa CSV frameovima:

```powershell
./build/fluid_sim.exe --nx 64 --ny 64 --steps 500 `
  --output-interval 10 --output-dir output
```

Novi run briše samo stare `particles_*.csv` fajlove u izabranom output direktoriju. Za 500 koraka sa intervalom 10 očekuje se 51 frame.

## Benchmark

```powershell
./build/fluid_sim.exe --benchmark
```

Rezultati se upisuju u:

- `benchmarks/bench_64x64.csv`
- `benchmarks/bench_128x128.csv`
- `benchmarks/bench_256x256.csv`
- `benchmarks/benchmark_summary.csv`

Benchmark mjeri particle-to-grid, gravity, pressure solve, grid-to-particle i advekciju. SFML rendering nije uključen.

### Referentni benchmark

Referentni benchmark služi za poređenje verzija koda (v0, v1, v2...). Mreža je 128x128, 200 koraka, seed 42, 13137 čestica, a vrijeme je medijan od 5 ponavljanja:

```powershell
./build/fluid_sim.exe --reference --version v0-naive --repeats 5
```

Ispiše se rezultat i jedan red se dopisuje u `benchmarks/reference.csv`. Ispiše se i kontrolni broj (prosječna pozicija čestica i kineticka energija). Sekvencijalne verzije moraju dati iste kontrolne brojeve kao v0, a paralelne smiju imati malo odstupanje. Pravila mjerenja (punjač, zatvoreni programi, pauziran OneDrive), tabela rezultata i imena grana i tagova su u `docs/04-Performansa-Evaluacija/`.

## Python vizualizacija

Python alat ostaje namijenjen CSV analizi i exportu animacija:

```powershell
python visualization/visualize.py --dir output --frame 100 --save output/frame_00100.png
python visualization/visualize.py --dir output --save animation.gif --fps 30
```

## Poznata ograničenja

- Particle-density drift može nastati tokom dugih simulacija.
- Jacobi solver može zahtijevati više iteracija na većim mrežama.
- Refrakcija i refleksija su 2D vizuelne aproksimacije.
- Nema viskoznosti, surface tension modela ni 3D proširenja.
- Implementacija je namjerno sekvencijalna radi budućeg poređenja optimizacija.