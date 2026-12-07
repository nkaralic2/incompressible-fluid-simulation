# Tabela rezultata

> Historijski zapis. Aktuelni postupak i rezultati su u [dokumentaciji projekta](../README.md).

Ovdje su historijski rezultati po danima. [Završna evaluacija](../rezultati.md) daje uporediva mjerenja s tačnim commitom, računarom i build postavkama.

## Kako se dobije red u tabeli

Referentni benchmark (fiksni seed 42, mreža 128x128, 200 koraka, isti broj čestica) pokreće se ovako, iz korijena projekta:

```powershell
./build/fluid_sim.exe --reference --version test-build --repeats 5 --reference-csv output/reference-R2.csv
```

Program ispiše rezultat i dopiše jedan red u zadani CSV:

```
verzija,broj_niti,ukupno_ms,ms_po_koraku,broj_cestica,koraka,mreza,ponavljanja,prosj_x,prosj_y,kineticka_energija
```

- `ukupno_ms` je medijan od 5 ponavljanja (min i max su u ispisu na ekranu).
- Očekivani `broj_cestica` za ovu konfiguraciju je 13137. Ako je drugačiji, neko je promijenio konfiguraciju.
- Kontrolni brojevi (`prosj_x`, `prosj_y`, `kineticka_energija`) moraju za sekvencijalne verzije ostati isti kao u v0. Za paralelne verzije dozvoljeno je malo odstupanje (zbog redoslijeda sabiranja), ali ga treba navesti u koloni "Napomena".

## Formula za ubrzanje

```
ubrzanje = ms_po_koraku(v0-naive) / ms_po_koraku(trenutna verzija)
```

Ubrzanje se računa samo između mjerenja **na istom računaru** (R1 do R4, vidi [zapis o profiliranju](profiliranje-i-specifikacije.md)).

## Tabela

| Verzija | Git tag / commit | Računar | Broj niti | ms/korak | Ukupno (ms) | Ubrzanje vs v0 | Kontrolni brojevi OK | Šta je promijenjeno |
|---|---|---|---|---|---|---|---|---|
| v0-naive | `v0-naive` / `a1865ad` | R1 | 1 | 4.630 | 926.043 | 1.00x | referentni | Početna sekvencijalna verzija, zamrznuta |
| v0-naive | `v0-naive` / `a1865ad` | R2 | 1 | 8.666 | 1733.104 | 1.00x | referentni | Početna verzija, bazno mjerenje za Dan 4 na R2 |
| v1-sequential | `v1-sequential` / `0f63305` | R2 | 1 | 2.707 | 541.440 | 3.20x | identični v0 | Jacobi V2, optimizovani FLIP transferi i ponovna upotreba bafera |
| main bez OpenMP-a | `main` / `31941d3` | R1 | 1 | 1.413 | 282.554 | 3.28x | identicni v0 | Osnova prije OpenMP u transferima, izmjereno na R1 |
| v2-omp-transfer | `06ec5e6` (PR) | R1 | 1 | 1.947 | 389.350 | 2.38x | identicni v0 | gridToParticle: parallel for po cesticama, bez race conditiona (build s USE_OPENMP=ON). Ubrzana je samo faza Grid-to-Particle; ukupno vrijeme je 0.73x u odnosu na main bez OpenMP-a (1.413 ms/korak), tj. sporije |
| v2-omp-transfer | `06ec5e6` (PR) | R1 | 4 | 4.335 | 867.068 | 1.07x | identicni v0 | isto; ukupno 0.33x u odnosu na main bez OpenMP-a, sporije jer pressure solver s vise niti usporava |
| main nakon PR #14 i #15 (bez OpenMP-a) | `main` / `f0db1ee` | R1 | 1 | 1.386 | 277.147 | 3.34x | identicni v0 | Nova osnova nakon spajanja gridToParticle i solver popravke; razlika prema 282.554 je u granicama suma |
| v2-omp-transfer-solver | `main` / `f0db1ee` | R1 | 1 | 1.461 | 292.290 | 3.17x | identicni v0 | OpenMP build s 1 niti; 0.95x u odnosu na obican build (1.386 ms/korak). Prije popravke solvera bio je 0.73x |
| v2-omp-transfer-solver | `main` / `f0db1ee` | R1 | 4 | 4.496 | 899.204 | 1.03x | identicni v0 | 0.31x u odnosu na obican build; pressure solve s vise niti i dalje sporiji, uzrok nije utvrdjen |
| v2-omp-advekcija | `4ee838f` | R1 | 1 | 1.463 | 292.500 | 3.17x | identicni v0 | Advekcija: parallel for po cesticama; faza Advection+Coll 157.9 ms |
| v2-omp-advekcija | `4ee838f` | R1 | 2 | 2.688 | 537.661 | 1.72x | identicni v0 | Advection+Coll 97.2 ms (1.62x); ukupno sporije zbog pressure solvera |
| v2-omp-advekcija | `4ee838f` | R1 | 4 | 3.947 | 789.386 | 1.17x | identicni v0 | Advection+Coll 66.7 ms (2.37x; ukljucuje sekvencijalni handleCollisions); ukupno sporije zbog pressure solvera |

**Napomena uz R1 redove (Dan 5, Osoba B):** faza Grid-to-Particle: 33.2 ms (1 nit) -> 18.7 ms (4 niti), 1.7x. Ukupno vrijeme s vise niti je sporije jer pressure solve pri 4 niti trosi 740 ms naspram 130 ms s jednom niti (--timed). Isprobano i odbaceno: particleToGrid s kopijom mreze po niti (54.3 ms sekvencijalno, 64.1 ms s 2 niti, 74.9 ms s 4 niti, uz promijenjene kontrolne brojeve s 2 i 4 niti, zbog redoslijeda sabiranja).

Starija [benchmark arhiva](../../benchmarks/arhiva/reference.csv) čuva sirove eksperimente. Za neke redove nedostaju podaci o računaru ili buildu, a traženi broj niti u imenu može se razlikovati od zabilježenog `broj_niti`. Završni CSV-ovi vode rezultate po računaru.

**Napomena uz v0-naive:** službeno mjerenje 2.12.2026 na R1, na punjaču, zatvoreni programi, OneDrive pauziran. Medijan od 5 ponavljanja 926.043 ms (min 910.695, max 962.596). Kontrolni brojevi: `prosj_x` 1.821539885, `prosj_y` 0.077361223, `kineticka_energija` 507.133683767 (identični probnim pokretanjima). Broj čestica 13137.

## Profil v0-naive (top 5 funkcija)

AMD uProf 6.0.1520, `collect --config tbp`, R1, `RelWithDebInfo` build, `--reference --version v0-naive --repeats 5`. Ukupno CPU vrijeme procesa 4.693 s (pod profilerom medijan 940.617 ms, 4.703 ms/korak). Dokaz: [uProf izvoz](../../profiles/R1/v0-naive/report.csv).

| # | Funkcija | CPU_TIME (s) | Udio |
|---|---|---|---|
| 1 | `PressureSolver::solve` | 2.468 | 52.6% |
| 2 | `FLIPSimulator::interpolateU` | 0.675 | 14.4% |
| 3 | `FLIPSimulator::interpolateV` | 0.523 | 11.1% |
| 4 | `FLIPSimulator::particleToGrid` | 0.263 | 5.6% |
| 5 | `FLIPSimulator::updateParticlePositions` | 0.242 | 5.2% |

Udio = CPU_TIME / 4.693 s. Prvih 10 funkcija čini oko 98% vremena (cijela lista je u `report.csv`).

## Pravila za grane i tagove

Grane (jedna po dijelu koda koji se optimizuje, nazivi prate faze iz benchmarka):

| Grana | Šta se mijenja |
|---|---|
| `feature/pressure` | Jacobi solver pritiska |
| `feature/transfer` | P2G i G2P (prenos brzina čestice i mreža) |
| `feature/advection` | Pomjeranje čestica i sudari |
| `feature/openmp` | OpenMP paralelizacija |
| `feature/simd` | Vektorizacija |

Pravila:
1. Nikad se ne radi direktno na `main`. Svaka promjena ide preko grane i merge-a.
2. Prije merge-a pokrenuti `./build/fluid_sim.exe --test` (mora biti 11/11) i `--reference`, pa provjeriti kontrolne brojeve.
3. Poslije merge-a napraviti tag `vN-ime` (npr. `v1-pressure`) i dodati red u tabelu iznad.
4. Tag `v0-naive` se nikad ne pomjera i ne briše.

## Šta se bilježi u koloni "Šta je promijenjeno"

Jedna rečenica: koja funkcija, koja promjena, zašto (npr. "Jacobi petlja paralelizovana s OpenMP, `#pragma omp parallel for` po redovima"). Ako je promjena mijenjala numeričke rezultate, napisati i to.

## Dan 3 — mreža i alokacije

Analiza v0 našla je osam privremenih alokacija pri svakom pozivu `extrapolateVelocities()`. uProf je toj funkciji pripisao oko 4–6% CPU vremena. Polja mreže već se čuvaju u ravnim nizovima.

U izdvojenoj verziji s grid baferima simulator pri konstruisanju rezerviše četiri bafera maski i ponovo ih koristi pri svakom koraku. Ista petlja obrađuje horizontalne i vertikalne brzine. Zamjena trenutne i sljedeće maske na kraju svakog prolaza čuva pravilo da tek popunjena lica učestvuju od sljedećeg prolaza. Zadržano je kopiranje oznaka između već rezervisanih maski jer su dvije isprobane varijante bez tog kopiranja imale više medijane u mjerenju same funkcije.

Mjereno u odnosu na `5699efe` na AMD Ryzen 5 3500U, MSYS2 GNU g++ 16.2.0, `RelWithDebInfo`, jedna nit. Referenca je pet naizmjeničnih pokretanja po verziji (128×128, 200 koraka, seed 42, 13 137 čestica). Izdvojeno mjerenje ekstrapolacije koristi isti snimak polja, 301 poziv po seriji i medijan pet serija. Priprema polja je izvan mjerenog intervala.

| Mjerenje | Prije | Poslije |
|---|---:|---:|
| Alokacije po pozivu ekstrapolacije, od prvog poziva | 8 | 0 |
| Ekstrapolacija, medijan (µs po pozivu) | 320.6 | 316.1 |
| Ekstrapolacija, raspon pet medijana (µs) | 303.3–412.8 | 286.7–392.3 |
| Cijela simulacija, medijan (ms/korak) | 7.723 | 7.793 |
| Cijela simulacija, raspon (ms/korak) | 7.507–8.435 | 7.566–7.822 |

Ponovljene alokacije su uklonjene. Rasponi vremena se preklapaju, pa mjerenja ne potvrđuju ubrzanje cijele simulacije. Prošlo je 11/11 postojećih testova i posebna provjera širenja brzine na tačno tri sloja. Kontrolni brojevi su identični (`prosj_x=1.821539885`, `prosj_y=0.077361223`, `kineticka_energija=507.133683767`). CSV kadrovi identični su na obje provjerene mreže, 11/11 na 128×128 i 5/5 na 96×64.

## Optimizacija - validacija simulacije

Na AMD Ryzen 5 3500U provjereni su dostupni commitovi solvera, grid bafera i transfera. Svaki commit izgrađen je zasebno sa GNU g++ 16.2.0, `-O2 -g -DNDEBUG -fno-omit-frame-pointer`. Za sve verzije korišten je isti ulaz (128×128, 200 koraka, seed 42, 13 137 čestica, jedna nit). Provjera obuhvata `--test`, kontrolne brojeve iz `--reference` i poređenje svih 11 CSV kadrova s referencom `v0-naive`.

| Verzija | Commit | Testovi | Kontrolni brojevi prema v0 | Identični CSV kadrovi |
|---|---|---:|---|---:|
| `v0-naive` | `a1865ad` | 11/11 | Referenca | 11/11 |
| A1 — rjeđa provjera konvergencije | `6ed918e` | 11/11 | Identični | 11/11 |
| A2 — lista ćelija s fluidom | `22eebd2` | 11/11 | Identični | 11/11 |
| A3 — red-black Gauss–Seidel | `c54f00e` | 11/11 | Različiti | 0/11 |
| B — grid baferi | `6f1116c` | 11/11 | Identični | 11/11 |
| C — transferi | `6c24413` | 11/11 | Identični | 11/11 |

CSV kadrovi poređeni su po sadržaju fajlova s pozicijama i brzinama čestica. Kontrolni brojevi za `v0-naive` su `prosj_x=1.821539885`, `prosj_y=0.077361223`, `kineticka_energija=507.133683767`. Za A3 su izmjereni `prosj_x=1.734817945`, `prosj_y=0.119953536`, `kineticka_energija=1409.854457863`. Kod A3 vizuelna razlika posebno se vidi uz desni zid u kadru 80. A3 je zasebna varijanta solvera za poređenje pri istoj tačnosti.

![Poređenje čestica za v0, B, C i A3](../slike/dan-3-d-kadrovi.png)

Za sekvencijalnu verziju zadržan je postojeći raspored čestica (`AoS`). Analiza memorije iz Dana 2 procjenjuje malu korist od odvojenih nizova u petljama koje istovremeno koriste poziciju i brzinu, pa predlaže da se SoA razmotri uz SIMD. Rezultati iz tabele odnose se na navedene commitove. Nakon izmjene solvera ili transfera provjera se ponavlja za novi commit.

## Dan 3 — profiliranje B i D

Mjerenje je urađeno na AMD Ryzen 5 3500U (Windows 10, GNU g++ 16.2.0, RelWithDebInfo, OpenMP isključen). Za svaki profil pokrenut je isti referentni slučaj iz prethodnih evaluacija (`--reference --repeats 5`, mreža 128×128, 200 koraka, seed 42, 13 137 čestica i jedna nit simulacije). AMD uProf 5.3.521 Hotspots uzorkovao je `CPU_TIME` svakih 10 ms. Adrese su povezane sa simbolima izvornog builda prema postupku iz [uputstva za profiliranje](profiliranje-i-specifikacije.md). Segment `.text` snimljene kopije identičan je izvornom buildu.

### B — grid baferi

Polazni profil je snimljen na `afac7a1`, prvobitnom commitu osobe D. On sadrži tabelu i sliku validacije te ima isti izvršni kod kao baza osobe B (`5699efe`) i `v0-naive`. Profil poslije izmjene snimljen je na `e4891ac`. Tabela prikazuje medijan i raspon tri snimanja po verziji, na istom računaru.

| Mjerenje | Prije (D, kod v0) | Poslije (B) |
|---|---:|---:|
| Udio CPU uzoraka pripisan ekstrapolaciji (%) | 4.8 (3.9–5.3) | 5.1 (4.9–5.5) |
| Ekstrapolacija, procjena CPU ms/korak | 0.38 (0.30–0.40) | 0.37 (0.37–0.40) |
| Cijela simulacija pod profilerom (ms/korak) | 9.130 (8.336–9.563) | 8.417 (8.166–8.484) |

Medijan od 4.8% za polaznu verziju poklapa se s profilom v0 na R1 i uklapa se u raspon 4–6% iz analize memorije Dana 2. Analiza transfera iz Dana 2 izdvojila je provjere susjednih lica kao najveći dio troška ekstrapolacije. Mjerenje alokacija potvrđuje pad sa 8 na 0 po pozivu. Rasponi uProf procjena se preklapaju, pa je mjerljiva korist ove izmjene smanjen broj alokacija, uz identične kontrolne brojeve i kadrove. Vremena pod profilerom zabilježena su uz snimanja. Službena mjerenja su u [referentnom CSV-u](../../benchmarks/arhiva/reference.csv).

Izvorni uProf izvještaji, tabele funkcija i referentni redovi su u [folderu profila](../../profiles/R2/dan-3/). Iz putanja sesija u izvezenim izvještajima uklonjeni su lokalni dijelovi putanja.

### D — ponovna validacija solvera, transfera i spojene verzije

Provjereni su objavljeni commitovi solvera `V1`, `V2` i `V3`, samostalna treća verzija transfera i spojeni kod. Za svaki build pokrenut je `--test`, `--reference --repeats 2` i poređenje 11 CSV kadrova s v0 u koracima od 20. Za sve redove kontrolni brojevi poklapaju se s pripadajućim redom [ranijih mjerenja solvera i transfera](../../benchmarks/arhiva/reference.csv). Rezultati su u [CSV-u validacije](../../benchmarks/R2/dan-3/validacija.csv).

| Verzija | Commit | Testovi | Kontrolni brojevi prema v0 | Identični CSV kadrovi |
|---|---|---:|---|---:|
| D — kod v0 | `afac7a1` | 11/11 | Referenca | 11/11 |
| B — grid baferi | `e4891ac` | 11/11 | Identični | 11/11 |
| A — V1 (rjeđa provjera konvergencije) | `f1d4f8f` | 11/11 | Identični | 11/11 |
| A — V2 (lista ćelija s fluidom) | `587b8bf` | 11/11 | Identični | 11/11 |
| A — V3 (red-black Gauss–Seidel) | `c7d325f` | 11/11 | Različiti | 0/11 |
| C — v3 transfera | `b6f4bfb` | 11/11 | Identični | 11/11 |
| Spojeni main (A+B+C) | `0cac2f5` | 11/11 | Različiti | 0/11 |

Spojeni kod daje iste kontrolne brojeve kao V3 solvera (`prosj_x=1.734817945`, `prosj_y=0.119953536`, `kineticka_energija=1409.854457863`). Rezultat potvrđuje nalaz prethodne validacije o promjeni numeričkog izlaza s red-black Gauss–Seidelom. Prolaz postojećih testova potvrđuje osnovna svojstva simulacije. Ubrzanje alternativnog solvera pri istoj tačnosti zahtijeva zasebno poređenje.

### Spojeni main — pet najskupljih funkcija

Snimljen je `0cac2f5`, koji ima isti izvršni kod kao `27a977a` nakon spajanja dokumentacije osobe D. U jednom [Hotspots snimanju](../../profiles/R2/dan-3/main-1/report.csv) s pet ponavljanja ukupno uzorkovano CPU vrijeme procesa je 2.60 s, a medijan trajanja po koraku pod profilerom je 2.973 ms.

| Funkcija | CPU_TIME (s) | Udio |
|---|---:|---:|
| `FLIPSimulator::updateParticlePositions` | 1.24 | 47.69% |
| `FLIPSimulator::gridToParticle` | 0.36 | 13.85% |
| `FLIPSimulator::particleToGrid` | 0.34 | 13.08% |
| `PressureSolver::solve` | 0.30 | 11.54% |
| `FLIPSimulator::extrapolateFaces` | 0.08 | 3.08% |

Najviše uzoraka sada odlazi na advekciju čestica. Isti profil toj funkciji pripisuje i interpolaciju koju je kompajler ugradio u njen kod. Udio iz tabele predstavlja direktno pripisane uzorke.

## Dan 4 — ponovno profiliranje zajedničke sekvencijalne verzije

Osoba B je 5.12.2026. izgradila i profilirala tagove `v0-naive` (`a1865ad`) i `v1-sequential` (`0f63305`). Profil za Dan 3 na `0cac2f5` odnosi se na sklop s V3 solverom. Ovaj profil je snimljen poslije prelaska na V2 solver.

| Postavka | Vrijednost |
|---|---|
| Računar | R2, AMD Ryzen 5 3500U, Windows 10 Pro, na punjaču, Balanced |
| Build | GNU g++ 16.2.0, CMake 4.5.0, Ninja, RelWithDebInfo (`-O2 -g -DNDEBUG -fno-omit-frame-pointer`) |
| Opcije | `USE_OPENMP=OFF`, `USE_NATIVE=OFF`, `USE_GPROF=OFF` |
| Referentni slučaj | 128×128, 200 koraka, 13 137 čestica, seed 42, jedna nit simulacije |
| Profiler | AMD uProf 5.3.521, Hotspots, `CPU_TIME` svakih 10 ms |
| Ponovljena snimanja | Tri snimanja po tagu, `--reference --repeats 10`, naizmjeničan redoslijed verzija |
| Benchmark bez profilera | Tri serije po tagu, `--reference --repeats 5`, isti redoslijed |
| Testovi | 11/11 na oba builda |

### Vrijeme izvršavanja bez profilera

U glavnu tabelu upisana je srednja od tri medijanske serije po verziji. Redovi R2 u zajedničkom [referentnom CSV-u](../../benchmarks/arhiva/reference.csv) imaju sufiks `-R2-dan4`. Sva pojedinačna mjerenja, uključujući mjerenja obavljena uz profiler, su u [CSV-u snimanja](../../profiles/R2/dan-4/snimanja.csv).

| Verzija | Medijan (ms/korak) | Raspon tri medijana (ms/korak) | Ubrzanje na R2 | Kontrolni brojevi |
|---|---:|---:|---:|---|
| `v0-naive` | 8.666 | 8.642–8.772 | 1.00x | Referenca |
| `v1-sequential` | 2.707 | 2.668–2.743 | 3.20x | Identični v0 |

Kontrolni brojevi svih serija i profila su `prosj_x=1.821539885`, `prosj_y=0.077361223` i `kineticka_energija=507.133683767`. Odnos vremena računa se iz dva mjerenja na R2.

### Pet najskupljih funkcija prije i poslije optimizacije

CPU sekunde obuhvataju deset pokretanja u jednom snimanju. Rang je prema medijanu CPU sekundi iz tri snimanja. Udio je medijan procenta CPU vremena procesa, izračunat za svako snimanje zasebno. Uzorci su pripisani kodu koji je bio na CPU-u. Pozivi koje kompajler ugradi u drugu funkciju broje se pod funkcijom koja ih sadrži.

| Verzija | Ukupno CPU sekundi, medijan | Raspon |
|---|---:|---:|
| `v0-naive` | 14.39 | 14.04–14.79 |
| `v1-sequential` | 5.32 | 4.86–5.42 |

#### v0-naive

| # | Funkcija | CPU s | Udio |
|---:|---|---:|---:|
| 1 | `PressureSolver::solve` | 6.74 | 46.65% |
| 2 | `FLIPSimulator::interpolateU` | 2.09 | 14.52% |
| 3 | `FLIPSimulator::interpolateV` | 2.06 | 14.53% |
| 4 | `FLIPSimulator::particleToGrid` | 1.03 | 6.96% |
| 5 | `FLIPSimulator::extrapolateVelocities` | 0.74 | 5.14% |

#### v1-sequential

| # | Funkcija | CPU s | Udio |
|---:|---|---:|---:|
| 1 | `FLIPSimulator::updateParticlePositions` | 2.52 | 47.23% |
| 2 | `FLIPSimulator::particleToGrid` | 0.73 | 13.47% |
| 3 | `FLIPSimulator::gridToParticle` | 0.51 | 10.29% |
| 4 | `PressureSolver::solve` | 0.51 | 10.49% |
| 5 | `PressureSolver::computeDivergence` | 0.19 | 3.57% |

### Nalaz za osobu C

Na početnoj verziji je `PressureSolver::solve` na vrhu liste s 46.65% CPU uzoraka. To potvrđuje poredak iz Dana 2. Na `v1-sequential` procjena vremena direktno u toj funkciji pala je sa 6.74 na 0.51 CPU s po snimanju.

Na `v1-sequential` prvo mjesto u sva tri snimanja zauzima `FLIPSimulator::updateParticlePositions`. Medijan udjela je **47.23%**, a raspon je **45.68–51.85%**. U njemu se računaju bilinearne interpolacije komponenti brzine za početnu i srednju poziciju u svakom RK2 podkoraku. U v0 se dio tog rada prikazuje pod zasebnim funkcijama interpolacije, pa se vlastita vremena `updateParticlePositions` iz dviju tabela ne mogu koristiti kao mjera ubrzanja cijele advekcije.

Osobi C je polazna tačka `v1-sequential`. U advekciji prvo treba izdvojiti trošak računanja indeksa i težina i čitanja brzina, izabrati jednu izmjenu te ponoviti benchmark i provjeru kontrolnih brojeva. Izvorni [CSV prije](../../profiles/R2/dan-4/hotspots-v0-naive.csv), [CSV poslije](../../profiles/R2/dan-4/hotspots-v1-sequential.csv) i detaljni izvještaji šest sesija dostupni su u [folderu profila](../../profiles/R2/dan-4/).

### Dokazi i ponavljanje postupka

uProf je snimao kopije izvršnih fajlova bez debug simbola jer izvoz detaljnog izvještaja na ovoj instalaciji ima problem s ugrađenim GNU simbolima. Za svih šest kopija potvrđeno je da je `.text` identičan izvornom buildu. Imena su dobijena iz adresa i simbola izvornog izvršnog fajla. Snimanja su rađena bez call stacka, pa udjeli predstavljaju direktno pripisane uzorke. Iz izvezenih CSV izvještaja uklonjene su lokalne putanje sesija.

![Poređenje uProf rezultata za v0-naive i v1-sequential](../slike/uprof-v0-v1-R2.png)

## Raniji OpenMP eksperimenti

U ranijim probama Dana 5, particleToGrid je isproban na oba nacina iz plana i ostaje sekvencijalan. Kopija mreze po niti: 64.1 ms (2 niti), 74.9 ms (4 niti). omp atomic: 118.4 ms (1 nit), 128.6 ms (2 niti), 130.2 ms (4 niti), naspram oko 55 ms sekvencijalno. Obje varijante mijenjaju kontrolni broj s 2 i 4 niti (atomic: 401.43 i 404.00, kopija: 372.5 i 447.4 umjesto 507.133684) zbog redoslijeda sabiranja.

U ranijem lokalnom eksperimentu sa sekvencijalnim solverom pritiska i paralelnim ostalim fazama ukupno vrijeme bilo je 306.1 ms (1 nit), 233.5 ms (2 niti) i 220.4 ms (4 niti), uz kinetičku energiju 507.133684. Verzija sa 4 niti bila je oko 1.26× brža od tadašnjeg sekvencijalnog builda (277.147 ms). Odluka o grananju solvera prema veličini mreže opisana je u [završnoj evaluaciji](../rezultati.md).

## Dan 5 — mjerenja za R2

Sekvencijalni `v2` zasniva se na commitu `7cfe8bc`. Provjera potvrđuje iste kontrolne brojeve kao kod v0 i v1 te 16 identičnih CSV kadrova na dvije mreže. Za završni kod `5e29db4` izmjereni su sekvencijalni, SIMD, OpenMP i kombinovani buildovi pod jednakim uslovima.

[Validacija v2, postavke builda i rezultati Dana 5](dan-5.md) · [Mjerni CSV za Ryzen 5 3500U](../../benchmarks/R2/dan-5/R2-ryzen-3500u-mjerenja.csv)
