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

## Dan 3 — Osoba D, validacija simulacije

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
