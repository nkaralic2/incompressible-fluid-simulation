# 2D PIC/FLIP simulacija fluida

Sekvencijalna 2D simulacija nekompresibilnog fluida u C++17. Projekat koristi PIC/FLIP metodu, MAC mrežu i Jacobi pressure solver za dam-break scenario.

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

Fizika je namjerno sekvencijalna. OpenMP i SIMD su dostupni samo kao CMake opcije (isključene po zadanom, vidi odjeljak "CMake opcije"), a u kodu još nema OpenMP direktiva. CUDA nije uključena.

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
| `USE_OPENMP` | Dodaje `-fopenmp` | U kodu još nema `#pragma omp`, pa ubrzanja nema. Brojke su identične zadanom buildu. |
| `USE_NATIVE` | Dodaje `-march=native` | Brojke se malo razlikuju od zadanog builda (npr. `divAfter` 1.20714 → 1.20717), pa se kontrolni brojevi porede s tolerancijom. |
| `USE_GPROF` | Dodaje `-pg` | Sama opcija nije testirana. Ručni `-pg` build na MinGW-u daje prazan gprof profil, pa se za profiliranje koristi AMD uProf (vidi `docs/04-Performansa-Evaluacija/01-Profiliranje-i-specifikacije.md`). |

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

## Sekvencijalna simulacija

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