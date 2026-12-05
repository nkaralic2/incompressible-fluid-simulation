# Tabela rezultata

Dan 1, Osoba D. Ovdje se bilježi svaka verzija koda, njen ms/korak i ubrzanje u odnosu na v0.

## Kako se dobije red u tabeli

Referentni benchmark (fiksni seed 42, mreža 128x128, 200 koraka, isti broj čestica) pokreće se ovako, iz korijena projekta:

```powershell
./build/fluid_sim.exe --reference --version v0-naive --repeats 5
```

Program ispiše rezultat i dopiše jedan red u `benchmarks/reference.csv`:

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

Ubrzanje se računa samo između mjerenja **na istom računaru** (R1 do R4, vidi `01-Profiliranje-i-specifikacije.md`).

## Tabela

| Verzija | Git tag / commit | Računar | Broj niti | ms/korak | Ukupno (ms) | Ubrzanje vs v0 | Kontrolni brojevi OK | Šta je promijenjeno |
|---|---|---|---|---|---|---|---|---|
| v0-naive | `v0-naive` / `a1865ad` | R1 | 1 | 4.630 | 926.043 | 1.00x | referentni | Početna sekvencijalna verzija, zamrznuta |
| v1-pressure | | | | | | | | |
| v2-transfer | | | | | | | | |
| v3-advection | | | | | | | | |
| v4-openmp | | | | | | | | |

Svaki novi red: jedan git tag, jedna promjena, jedno mjerenje.

**Napomena uz v0-naive:** službeno mjerenje 2.12.2026 na R1, na punjaču, zatvoreni programi, OneDrive pauziran. Medijan od 5 ponavljanja 926.043 ms (min 910.695, max 962.596). Kontrolni brojevi: `prosj_x` 1.821539885, `prosj_y` 0.077361223, `kineticka_energija` 507.133683767 (identični probnim pokretanjima). Broj čestica 13137.

## Profil v0-naive (top 5 funkcija)

AMD uProf 6.0.1520, `collect --config tbp`, R1, `RelWithDebInfo` build, `--reference --version v0-naive --repeats 5`. Ukupno CPU vrijeme procesa 4.693 s (pod profilerom medijan 940.617 ms, 4.703 ms/korak). Dokaz: `profili/v0-naive/report.csv`.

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

![Poređenje čestica za v0, B, C i A3](dan-3-d-kadrovi.png)

Za sekvencijalnu verziju zadržan je postojeći raspored čestica (`AoS`). Analiza memorije iz Dana 2 procjenjuje malu korist od odvojenih nizova u petljama koje istovremeno koriste poziciju i brzinu, pa predlaže da se SoA razmotri uz SIMD. Rezultati iz tabele odnose se na navedene commitove. Nakon izmjene solvera ili transfera provjera se ponavlja za novi commit.

## Dan 3 — profiliranje B i D

Mjerenje je urađeno na AMD Ryzen 5 3500U (Windows 10, GNU g++ 16.2.0, RelWithDebInfo, OpenMP isključen). Za svaki profil pokrenut je isti referentni slučaj iz prethodnih evaluacija (`--reference --repeats 5`, mreža 128×128, 200 koraka, seed 42, 13 137 čestica i jedna nit simulacije). AMD uProf 5.3.521 Hotspots uzorkovao je `CPU_TIME` svakih 10 ms. Adrese su povezane sa simbolima izvornog builda prema postupku iz [uputstva za profiliranje](01-Profiliranje-i-specifikacije.md). Segment `.text` snimljene kopije identičan je izvornom buildu.

### B — grid baferi

Polazni profil je snimljen na `afac7a1`, prvobitnom commitu osobe D. On sadrži tabelu i sliku validacije te ima isti izvršni kod kao baza osobe B (`5699efe`) i `v0-naive`. Profil poslije izmjene snimljen je na `e4891ac`. Tabela prikazuje medijan i raspon tri snimanja po verziji, na istom računaru.

| Mjerenje | Prije (D, kod v0) | Poslije (B) |
|---|---:|---:|
| Udio CPU uzoraka pripisan ekstrapolaciji (%) | 4.8 (3.9–5.3) | 5.1 (4.9–5.5) |
| Ekstrapolacija, procjena CPU ms/korak | 0.38 (0.30–0.40) | 0.37 (0.37–0.40) |
| Cijela simulacija pod profilerom (ms/korak) | 9.130 (8.336–9.563) | 8.417 (8.166–8.484) |

Medijan od 4.8% za polaznu verziju poklapa se s profilom v0 na R1 i uklapa se u raspon 4–6% iz analize memorije Dana 2. Analiza transfera iz Dana 2 izdvojila je provjere susjednih lica kao najveći dio troška ekstrapolacije. Mjerenje alokacija potvrđuje pad sa 8 na 0 po pozivu. Rasponi uProf procjena se preklapaju, pa je mjerljiva korist ove izmjene smanjen broj alokacija, uz identične kontrolne brojeve i kadrove. Vremena pod profilerom zabilježena su uz snimanja. Službena mjerenja su u [referentnom CSV-u](../../benchmarks/reference.csv).

Izvorni uProf izvještaji, tabele funkcija i referentni redovi su u [folderu profila](profili/uprof-b-d/). Iz putanja sesija u izvezenim izvještajima uklonjeni su lokalni dijelovi putanja.

### D — ponovna validacija solvera, transfera i spojene verzije

Provjereni su objavljeni commitovi solvera `V1`, `V2` i `V3`, samostalna treća verzija transfera i spojeni kod. Za svaki build pokrenut je `--test`, `--reference --repeats 2` i poređenje 11 CSV kadrova s v0 u koracima od 20. Za sve redove kontrolni brojevi poklapaju se s pripadajućim redom [ranijih mjerenja solvera i transfera](../../benchmarks/reference.csv). Rezultati su u [CSV-u validacije](profili/uprof-b-d/validacija.csv).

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

Snimljen je `0cac2f5`, koji ima isti izvršni kod kao `27a977a` nakon spajanja dokumentacije osobe D. U jednom [Hotspots snimanju](profili/uprof-b-d/main-1/report.csv) s pet ponavljanja ukupno uzorkovano CPU vrijeme procesa je 2.60 s, a medijan trajanja po koraku pod profilerom je 2.973 ms.

| Funkcija | CPU_TIME (s) | Udio |
|---|---:|---:|
| `FLIPSimulator::updateParticlePositions` | 1.24 | 47.69% |
| `FLIPSimulator::gridToParticle` | 0.36 | 13.85% |
| `FLIPSimulator::particleToGrid` | 0.34 | 13.08% |
| `PressureSolver::solve` | 0.30 | 11.54% |
| `FLIPSimulator::extrapolateFaces` | 0.08 | 3.08% |

Najviše uzoraka sada odlazi na advekciju čestica. Isti profil toj funkciji pripisuje i interpolaciju koju je kompajler ugradio u njen kod. Udio iz tabele predstavlja direktno pripisane uzorke.
