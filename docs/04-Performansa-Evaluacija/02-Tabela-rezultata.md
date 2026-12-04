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

## Dan 3 — ponovna upotreba bafera za ekstrapolaciju

Poređenje commita `f54bf49` i grane `feature/grid-buffers` na računaru s AMD Ryzen 5 3500U, Windows build 19045, profil napajanja Balanced. Oba builda koriste GNU g++ 16.2.0, `RelWithDebInfo` i jednu nit. Svaki red je medijan pet referentnih izvršavanja (128×128, 200 koraka, seed 42, 13137 čestica). Redoslijed mjerenja bio je prije 1, poslije 1, poslije 2, prije 2.

| Verzija | Blok | Medijan (ms/korak) | Medijan (ms ukupno) | Min–max (ms ukupno) |
|---|---:|---:|---:|---:|
| Prije izmjene | 1 | 11.693 | 2338.516 | 1837.483–3487.619 |
| Ponovna upotreba bafera | 1 | 13.539 | 2707.849 | 2139.221–3002.014 |
| Prije izmjene | 2 | 10.196 | 2039.195 | 1724.876–3323.696 |
| Ponovna upotreba bafera | 2 | 12.311 | 2462.127 | 2056.051–3927.194 |

Medijan cijele simulacije bio je viši poslije izmjene u oba bloka, uz široke raspone pojedinačnih vremena. Ova mjerenja ne potvrđuju ubrzanje cijele simulacije. Lokalna provjera s brojanjem poziva `operator new` u `extrapolateVelocities()` na mreži 128×96 dala je 8, 8, 8 alokacija kroz prva tri poziva prije izmjene i 4, 0, 0 poslije izmjene.

Prošlo je 11/11 testova. Kontrolne vrijednosti u sve četiri serije bile su identične (`prosj_x=1.821539885`, `prosj_y=0.077361223`, `kineticka_energija=507.133683767`).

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

## Dan 3 — prenos brzina između čestica i mreže

Na grani `feature/transfer`, P2G provjerava granice za sva četiri susjedna lica odjednom kad su sva četiri unutar mreže. Uz rub provjerava pojedinačna lica. G2P ponovo koristi iste indekse i bilinearne težine za trenutno i prethodno polje brzine.

Poređenje s početnim commitom `f54bf49` na AMD Ryzen 5 3500U, Windows build 19045, profil napajanja Balanced, GNU g++ 16.2.0, `RelWithDebInfo` i jedna nit. U oba builda korištena je mreža 128×128, 200 koraka, seed 42 i 13137 čestica. Za mjerenje faza korišten je `--timed --nx 128 --ny 128 --steps 200 --seed 42 --no-output`, po pet pokretanja za svaki build uz izmjenjivan redoslijed.

| Faza | Medijan prije (ms za 200 koraka) | Raspon prije (ms) | Medijan poslije (ms za 200 koraka) | Raspon poslije (ms) |
|---|---:|---:|---:|---:|
| P2G | 228.13 | 209.30–249.94 | 205.05 | 192.09–255.70 |
| G2P | 194.02 | 177.68–218.84 | 94.80 | 88.70–111.25 |

G2P je potrošio 51.1% manje vremena. P2G faza uključuje klasifikaciju ćelija, ekstrapolaciju i kopiranje brzina. Njen medijan je niži za 10.1%, uz preklapanje raspona.

| Referentni blok | Prije (ms/korak) | Prije min–max (ms ukupno) | Poslije (ms/korak) | Poslije min–max (ms ukupno) |
|---|---:|---:|---:|---:|
| 1 | 10.463 | 1747.204–2356.968 | 7.672 | 1486.556–1694.688 |
| 2 | 8.518 | 1569.146–2071.391 | 7.247 | 1423.313–1509.703 |

Svaka vrijednost `ms/korak` u referentnoj tabeli je medijan pet ponavljanja iste konfiguracije. Svih 11 testova je prošlo, a kontrolne vrijednosti su identične u sva četiri bloka (`prosj_x=1.821539885`, `prosj_y=0.077361223`, `kineticka_energija=507.133683767`). Na dodatnoj provjeri mreže 11×7, rezultati oba prenosa poklopili su se tačno i za čestice u unutrašnjosti, na rubu i odmah izvan mreže.
