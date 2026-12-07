# Dan 1: Postavka alata i benchmarka, status

Datum: 29.11.2026. Sva mjerenja i provjere su rađene na računaru R1 (AMD Ryzen 5 5500H, Windows 11, GNU g++ 16.2.0, MSYS2 UCRT64).

## Pregled

| Osoba | Zadatak | Status |
|---|---|---|
| A | Profiler i specifikacije | **Gotovo**: profil s `--reference` urađen, dokaz sačuvan, top 5 u tabeli. Urađen i `hotspots` s call stackom (`report-callstack.csv`), Power mode za R1 upisan |
| B | CMake postavka | **Gotovo** na R1, čeka potvrdu da se gradi na računarima ostalih članova |
| C | Referentni benchmark | **Gotovo**, provjereno na R1 (kontrolni brojevi identični u odvojenim pokretanjima) |
| D | Git tag i tabela rezultata | **Gotovo**: tag `v0-naive` na `a1865ad` poslan na GitHub (potvrđeno s `git ls-remote`), prvi red u tabeli upisan |

## Osoba A: profiler i specifikacije

| Stavka | Rezultat |
|---|---|
| Profiler instaliran | AMD uProf 6.0.1520.0 |
| Profiliran `fluid_sim.exe` | da: `collect --config tbp` (`report.csv`) i `collect --config hotspots -g` s call stackom (`report-callstack.csv`) |
| Imena funkcija | na `RelWithDebInfo` buildu (`-g`) uProf sam ispisuje imena; skripta `scripts/resolve-uprof.ps1` treba samo za build bez `-g`, gdje se vide adrese |
| gprof | testiran s `-pg`, daje prazan flat profil, ne koristi se (dokumentirane druge rezerve) |
| Uputstvo za tim | `01-Profiliranje-i-specifikacije.md`, koraci 1 do 6 |
| Specifikacije | red R1 popunjen, R2 do R4 popunjavaju ostali |
| Prvi nalaz | v0 na R1: `PressureSolver::solve` 52.6% (tbp); s call stackom inclusive `solvePressure` 56.1%, advekcija 22.3%, `gridToParticle` 7.5%, `particleToGrid` 6.7% |

Detalji i probno mjerenje: `01-Profiliranje-i-specifikacije.md`, odjeljak 3.

## Osoba B: CMake postavka

Promjene su u `CMakeLists.txt`. Sve provjereno na R1 čistim buildom (`build` obrisan, konfiguracija bez `-DCMAKE_BUILD_TYPE`).

| Stavka | Rezultat |
|---|---|
| Zadani build | `RelWithDebInfo` (u konfiguraciji piše `Build type: RelWithDebInfo`) |
| Zastavice | `-O2 -g -DNDEBUG -fno-omit-frame-pointer -std=c++17` (provjereno u `flags.make`) |
| Testovi sa zadanim buildom | 11/11, brojke iste kao prije promjene (npr. `Occupied cells: 836 -> 448`) |
| `fluid_viewer` | izgrađen s novim CMake-om (pokretanje nije ponovo provjereno) |
| `USE_OPENMP` (isključen po zadanom) | uključen: OpenMP 5.2 pronađen (`-fopenmp`), 11/11, brojke **identične** zadanom buildu. U kodu na Danu 1 nije bilo `#pragma omp` (OpenMP je dodan na Danu 5) |
| `USE_NATIVE` (isključen po zadanom) | uključen: u zastavicama `-march=native`, 11/11, brojke se **malo razlikuju** (npr. `divAfter` 1.20714 → 1.20717, `peak divAfter` 0.540752 → 0.540739, 8.1497 → 8.14956) |
| `USE_GPROF` (isključen po zadanom) | dodan kao opcija, **sama opcija nije testirana**; ručni `-pg` build je testiran i daje prazan profil |

Zaključak: `USE_NATIVE` build nije bit-po-bit isti kao zadani, pa se kontrolni brojevi za takve verzije porede s tolerancijom, uz napomenu u tabeli rezultata.

### Otvoreno za Osobu B
- [x] Ukloniti `-DCMAKE_BUILD_TYPE=Release` iz komande u `README.md` (inače se zadani build pregazi) i dodati opis opcija (README ažuriran, commit `1fc6e89`).
- [ ] Svaki član tima: `git pull`, obrisati `build`, konfigurisati bez `-DCMAKE_BUILD_TYPE`, provjeriti `Build type: RelWithDebInfo`, izgraditi i pokrenuti `./build/fluid_sim.exe --test` (očekuje se 11/11). Rezultat upisati ovdje:

| Računar | Član | Build type | Testovi |
|---|---|---|---|
| R1 | Emira | RelWithDebInfo | 11/11 |
| R2 | Osoba B, Dan 4 | RelWithDebInfo | 11/11 za `v0-naive` i `v1-sequential` (provjereno 5.12.2026) |
| R3 | | | |
| R4 | | | |

## Osoba C: referentni benchmark

Zamijenjeni `include/Benchmark.hpp` i `src/Benchmark.cpp`, napravljene 4 izmjene u `src/main.cpp`. Komanda: `./build/fluid_sim.exe --reference --version <naziv> --repeats 5` (mreža 128x128, 200 koraka, seed 42, medijan od 5 ponavljanja, red se dopisuje u `benchmarks/reference.csv`).

| Provjera | Rezultat |
|---|---|
| Build | uspio |
| Testovi | 11/11 |
| Broj čestica | 13137 |
| Kontrolni brojevi stabilni kroz 5 ponavljanja | YES |
| Dva odvojena pokretanja | kontrolni brojevi **identični**: `prosj_x` 1.821539885, `prosj_y` 0.077361223, `kineticka_energija` 507.133683767 |
| Vrijeme (probna mjerenja na R1) | 1244, 1210 i 1225 ms za 200 koraka (6.05 do 6.22 ms/korak), razlika oko 3% |

Kontrolni brojevi iznad su "otisak" fizike za v0. Svaka sekvencijalna verzija koja računa isto mora dati iste brojke. Probna mjerenja nisu službena: službeno mjerenje za v0 radi se poslije commita i taga, na punjaču i sa zatvorenim programima.

## Osoba D: git i dokumentacija (završeno)

Pripremljeno: `02-Tabela-rezultata.md` (šablon tabele, formula ubrzanja, imena grana i tagova).

Urađeno:
- [x] Commitati sve izmjene (uključujući novu `extrapolateVelocities()` i izmjene Osoba B i C): commit `a1865ad`.
- [x] Napraviti tag `v0-naive` **poslije** što su B i C u kodu, pa provjeriti da tag gradi i da radi `--reference` (tag na `a1865ad`, poslan na GitHub).
- [x] Upisati prvi red (v0-naive) u tabelu rezultata.

## Rezultat dana

| Cilj | Stanje |
|---|---|
| Svi grade isti build | R1 i R2 da, R3 i R4 čekaju (vidi tabelu iznad) |
| Benchmark se može ponavljati | gotovo (kontrolni brojevi identični, vrijeme unutar oko 3%) |
| v0 zamrznuta u git tagu | gotovo: tag `v0-naive` na `a1865ad`, poslan na GitHub |

## Izmjene koda koje ulaze u v0

- `FLIPSimulator::extrapolateVelocities()` prepisana (širi brzinu do 3 sloja u zrak). Potvrđeno promjenom rezultata testa raspodjele: maksimum čestica u ćeliji 148 → 24, popunjene ćelije 381 → 448.
- `CMakeLists.txt`: zadani build `RelWithDebInfo`, prekidači `USE_OPENMP`, `USE_NATIVE`, `USE_GPROF` (svi isključeni).
- `Benchmark.hpp/.cpp` i `main.cpp`: referentni benchmark (`--reference`).
- `PressureSolver.cpp`: ispravljen komentar na vrhu fajla (znakovi u formulama).