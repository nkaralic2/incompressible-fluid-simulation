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
- CTest provjere i benchmark četiri režima
- Referentni benchmark (`--reference`) sa fiksnim seedom i kontrolnim brojevima
- SFML real-time viewer sa smooth water renderingom
- Python/Matplotlib alat za CSV analizu i animacije

Na referentnoj mreži 128×128 OpenMP raspoređuje G2P i RK2 advekciju po česticama. Jacobi iteracije koriste SIMD u SIMD buildu i ostaju na jednoj niti dok je broj aktivnih ćelija ispod 65 536. Time se na malim mrežama izbjegava trošak sinhronizacije između iteracija. P2G akumulacija ostaje serijska. [Rezultati i razlozi za taj izbor](docs/04-Performansa-Evaluacija/zavrsna-evaluacija/README.md)

## Struktura

```text
include/                 C++ header fajlovi
src/                     simulacija, solver, benchmark i SFML viewer
shaders/water.frag       GLSL shader za vodu
visualization/           Python/Matplotlib vizualizacija
benchmarks/              benchmark CSV rezultati
scripts/                 pokretanje benchmarka i obrada AMD uProf izvještaja
docs/                    dokumentacija i analiza performansi
CMakeLists.txt           CMake konfiguracija
```

## Potrebni alati

- C++17 compiler
- CMake 3.16 ili noviji
- SFML 3 za real-time viewer
- Python 3 i Ninja za poređenje buildova. NumPy i Matplotlib služe za vizualizaciju čestica.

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

Redovni build je podrazumijevano `RelWithDebInfo` (`-O2 -g -DNDEBUG -fno-omit-frame-pointer`). Za mjerenja iz završne evaluacije koristi konfiguracije ispod.

Ako SFML nije pronađen, CMake i dalje može izgraditi `fluid_sim`, ali neće kreirati `fluid_viewer` target.

## CMake opcije

Za ponovljivo poređenje GCC ili Clang buildova koristi `FLUID_BENCHMARK_MODE`. Svaki režim gradi se u svom direktoriju. Isti režimi koriste `-O3 -march=native -ffp-contract=off`.

| Režim | Broj niti | Vektorizacija |
|---|---|---|
| `sequential` | Jedna | Isključene SIMD direktive i automatska vektorizacija |
| `simd` | Jedna | `-fopenmp-simd` i automatska vektorizacija |
| `openmp` | `OMP_NUM_THREADS` | Isključene SIMD direktive i automatska vektorizacija |
| `openmp-simd` | `OMP_NUM_THREADS` | OpenMP i SIMD |

Prazan režim koristi redovne opcije `USE_OPENMP`, `USE_NATIVE` i `USE_GPROF`. Sve tri opcije su tada podrazumijevano isključene. `BUILD_SFML_VIEWER` upravlja izgradnjom vizualizatora.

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

## Ponovljiva mjerenja

Iz korijena repozitorija pokreni skriptu. Na Windowsu koristi MSYS2 UCRT64 terminal ili u PowerShellu dodaj UCRT64 `bin` u `PATH`. GCC mora imati odgovarajući OpenMP runtime. Za MSYS2 UCRT64 to je paket `mingw-w64-ucrt-x86_64-libgomp`.

~~~powershell
$env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
py -3 scripts/benchmark-modes.py --machine R2 --cpu "AMD Ryzen 5 3500U"
~~~

Na Linuxu istu komandu pokreni s `python3`, odgovarajućom oznakom računara i njegovim modelom procesora. Zadane mreže su 64×64, 128×128 i 256×256, uz 200 koraka i seed 42. OpenMP se mjeri s 1, 2, 4 i 8 niti. Svaka konfiguracija ima tri serije po pet ponavljanja. Skripta gradi četiri režima, pokreće testove i prekida mjerenje ako kontrolni brojevi ili veličina OpenMP tima odstupaju. Mjerenje samo jedne mreže možeš pokrenuti opcijom `--sizes 128`. Opcija `--output` bira novi direktorij za svako pokretanje.

Ako je odgovarajući UCRT64 `libgomp` paket raspakovan zasebno, dodaj `--openmp-root "C:/putanja/do/ucrt64"` gdje su njegovi direktoriji `bin` i `lib`.

U `output/bench-R2/` skripta sprema `reference-all.csv` s pojedinačnim serijama i `summary.csv` s medijanima, rasponima i ubrzanjima. `pressure-study.csv` čuva numerički eksperiment sa 100, 200 i 400 Jacobi iteracija. Tu su i logovi builda, vektorizacije i testova.

Za ručni build i jedno referentno mjerenje:

~~~powershell
cmake -S . -B build-simd -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFLUID_BENCHMARK_MODE=simd
cmake --build build-simd
./build-simd/fluid_sim.exe --reference --nx 128 --ny 128 --repeats 5 --version simd --reference-csv output/simd-R2.csv
./build-simd/fluid_sim.exe --pressure-study output/pressure-study-R2.csv
~~~

`--reference` mjeri cijelu simulaciju bez prikaza, inicijalizacije i dijagnostičkih redukcija. Za mjerenje pojedinih faza koristi `--timed` ili `--benchmark`. Njihova vremena nisu direktno zamjenjiva s referentnim mjerenjem.

## Rezultati i dokazi

- [Završna evaluacija, graf i postavke builda](docs/04-Performansa-Evaluacija/zavrsna-evaluacija/README.md)
- [Profil v0 i v1 na R2](docs/04-Performansa-Evaluacija/profili/dan-4-v1/poredjenje-hotspots.png)
- [Validacija v2 i raniji rezultati Dana 5](docs/04-Performansa-Evaluacija/dan-5/README.md)
- [Historijske tabele i rezultati eksperimenata](docs/04-Performansa-Evaluacija/02-Tabela-rezultata.md)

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
- P2G akumulacija i Jacobi na manjim mrežama izvršavaju se sekvencijalno.
