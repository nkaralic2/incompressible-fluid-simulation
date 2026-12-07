# 2D PIC/FLIP simulacija fluida

C++17 simulacija nestišljivog fluida koja koristi MAC mrežu i Jacobi solver za dam-break scenario. Projekat prati razvoj od naivne verzije do četiri režima izvršavanja provjerena benchmarkom i AMD uProf profilima.

## Rezultat

Na računaru R2 (Ryzen 5 3500U), na mreži 128×128, medijan je pao sa **2,269 na 1,550 ms po koraku** uz OpenMP + SIMD s osam niti. To je **1,46× ubrzanje** prema sekvencijalnom režimu istog koda. [Tabela, graf i dokazi](docs/rezultati.md)

## Pokretanje

Potreban je C++17 kompajler (GCC u primjeru), CMake i Ninja. Windows PowerShell s MSYS2 UCRT64:

```powershell
$env:Path = "C:/msys64/ucrt64/bin;" + $env:Path
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
./build/fluid_sim.exe --test
```

Na Linuxu koristi iste dvije CMake naredbe i `./build/fluid_sim --test`. Za kratku simulaciju pokreni `fluid_sim` s argumentima `--nx 64 --ny 64 --steps 100 --no-output`.

## Mjerenja u terminalu

Izgradi projekat prema prethodnim komandama, pa pokreni poređenje iz simulatora. Potrebni su Python 3 i GCC OpenMP runtime. Koristi oznaku i model računara na kojem mjeriš.

```powershell
./build/fluid_sim.exe --compare --machine R2 --cpu "AMD Ryzen 5 3500U"
```

`--compare` podrazumijevano mjeri mrežu 128×128 i pravi novi direktorij u `output/`. Pokreće četiri CMake režima bez SFML-a. U terminalu prikazuje **vrijeme svakog ponavljanja**, s medijanom i rasponom svake serije. Na kraju ispisuje tabelu ukupnih vremena i zasebnu tabelu vremena po fazama simulacije. `--compare --help` prikazuje opcije. [Postavke mjerenja](docs/metodologija.md#sva-mjerenja-jednom-komandom)

## SFML vizualizacija

Ako je SFML 3 dostupan pri konfigurisanju, redovni build kreira zaseban program `./build/fluid_viewer.exe` (`./build/fluid_viewer` na Linuxu). [Pokretanje i kontrole](docs/metodologija.md#vizualizacija)

## Dokumentacija

- [Verzije i optimizacije](docs/verzije.md) — šta se promijenilo i koji je profil vodio izmjene.
- [Ponavljanje mjerenja i pokretanje vizualizacije](docs/metodologija.md) — komande za sva četiri režima i AMD uProf.
- [Indeks](docs/README.md) — literatura i arhiva. Sirova mjerenja su u [`benchmarks/`](benchmarks/README.md), a AMD uProf izvozi u [`profiles/`](profiles/README.md).
