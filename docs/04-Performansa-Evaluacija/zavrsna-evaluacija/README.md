# Završna evaluacija

Na računaru R2, na referentnoj mreži 128×128, medijan je 2,269 ms/korak u sekvencijalnom režimu i 1,550 ms/korak uz OpenMP + SIMD s osam niti. To je **1,46× ubrzanje na istom kodu**. Svih 90 mjernih serija dalo je iste kontrolne brojeve za svoju mrežu.

![Vrijeme od v0 do kombinovane verzije i skaliranje na tri mreže](poredjenje-R2.png)

## Od naivne do završne verzije

Svaki build ponovo je mjeren bez profilera na R2, AMD Ryzen 5 3500U (4 jezgre, 8 logičkih niti), Windows 10 i GCC 16.2.0 iz MSYS2 UCRT64. Ulaz je 128×128, 200 koraka, seed 42 i 13 137 čestica. Tri serije po pet ponavljanja izvedene su izmjeničnim redoslijedom. Medijan u tabeli je medijan triju serija. Raspon obuhvata najniži i najviši medijan serije. [Pojedinačne serije](historija-R2.csv)

| Verzija | Commit | Niti | Medijan (ms/korak) | Raspon (ms/korak) | Ubrzanje prema v0 |
|---|---|---:|---:|---:|---:|
| `v0-naive` | `a1865ad` | 1 | 6,971 | 6,847–7,536 | 1,00× |
| `v1-sequential` | `0f63305` | 1 | 2,313 | 2,292–2,330 | 3,01× |
| `v2-sequential` | `7cfe8bc` | 1 | 2,212 | 2,129–2,304 | 3,15× |
| OpenMP + SIMD | `fa61bb3` | 4 | 1,497 | 1,427–1,512 | 4,66× |

Prva tri reda koriste izvorne buildove `RelWithDebInfo -O2` i dijagnostiku iz tih commitova. Završni build koristi `-O3 -march=native -ffp-contract=off -fopenmp` i preskače dijagnostičke redukcije tokom mjerenja. Historijsko ubrzanje zato obuhvata promjene koda, kompajlerskih opcija i dijagnostike. Efekat pojedinog režima mjeri se ispod na jednom commitu.

## Četiri režima na istom commitu

Mjeren je `fa61bb3` u režimu `RelWithDebInfo`, uz `-O3 -march=native -ffp-contract=off`, fiksni seed 42, 200 koraka i `OMP_DYNAMIC=FALSE`. Pet ponavljanja čini seriju, a svaka konfiguracija ima tri serije. Vrijeme je medijan u ms po koraku. U CSV-u su i rasponi, ubrzanje prema sekvencijalnom režimu, skaliranje prema jednoj niti iste varijante i efikasnost skaliranja. [90 serija s metapodacima](mjerenja-R2.csv), [30 sažetih rezultata](skaliranje-R2.csv)

| Režim | Niti | 64×64 | 128×128 | 256×256 |
|---|---:|---:|---:|---:|
| Sekvencijalni | 1 | 0,554 | 2,269 | 10,050 |
| SIMD | 1 | **0,486** | 2,246 | 9,412 |
| OpenMP | 1 | 0,586 | 2,349 | 10,179 |
| OpenMP | 2 | 0,562 | 2,285 | 8,690 |
| OpenMP | 4 | 0,562 | 1,917 | 7,072 |
| OpenMP | 8 | 0,561 | 1,808 | **6,010** |
| OpenMP + SIMD | 1 | 0,531 | 2,170 | 9,983 |
| OpenMP + SIMD | 2 | 0,533 | 1,904 | 8,126 |
| OpenMP + SIMD | 4 | 0,544 | 1,613 | 6,437 |
| OpenMP + SIMD | 8 | 0,532 | **1,550** | 6,279 |

- Na 64×64 dam-break ulaz ima 3 225 čestica. Prag od 4 096 čestica drži G2P i advekciju na jednoj niti i u OpenMP buildovima. SIMD samostalno ima najniži medijan, oko 1,14× prema sekvencijalnom režimu.
- Na 128×128 OpenMP + SIMD ima 1,41× ubrzanje sa četiri i 1,46× sa osam niti prema sekvencijalnom režimu. Rasponi za četiri i osam niti se preklapaju. Očekivana korist od dodatne četiri niti na ovom ulazu je mala.
- Na 256×256 OpenMP režim s osam niti ima najniži medijan (1,67×), a kombinovani režim na osam niti ima 1,60× ubrzanje prema sekvencijalnom. Rasponi ova dva režima se preklapaju. SIMD efekat zavisi od mreže i broja niti.

GCC izvještaji potvrđuju vektorizovane petlje u simulaciji. [SIMD](gcc-simd-R2.txt), [OpenMP + SIMD](gcc-openmp-simd-R2.txt)

## Šta se izvršava na više niti

Na 128×128 i 256×256 niti dijele grid-to-particle interpolaciju i RK2 advekciju. Jacobi sweep se dijeli tek kada ima najmanje **65 536 aktivnih ćelija pritiska**. Na 128×128 ih ukupno može biti najviše 16 384, a i na 256×256 ima manje od 65 536 unutrašnjih ćelija. Zasebne petlje nad cijelom mrežom prelaze na više niti kod najmanje 262 144 ukupne ćelije. Prijavljeni broj niti je veličina OpenMP tima provjerena izvan mjerenog intervala. Pragovi odlučuju gdje ga simulacija koristi. [Kod solvera](../../../src/PressureSolver.cpp), [petlje po česticama](../../../src/FLIPSimulator.cpp)

Jacobi u paralelnoj grani zadržava isti tim kroz sve iteracije. Svaki sweep ima barijeru jer naredna iteracija čita rezultate prethodne. Provjera konvergencije dodaje redukciju i sinhronizaciju. Raniji eksperiment pokazao je usporenje s paralelnim solverom na referentnom ulazu, pa trenutni kod na manjim mrežama koristi jednu nit za solver i SIMD kada ga build uključuje. Prag je odabrana politika izvršavanja. Zasebna kontrola solvera na sintetičkoj mreži 384×384 sa 145 924 aktivne ćelije dala je identična polja pritiska i brzine s jednom i četiri niti. [Raniji eksperimenti](../02-Tabela-rezultata.md#dan-5--mjerenja-za-r2), [kontrola solvera](jacobi-large.txt)

P2G akumulacija ostaje serijska. Ranije varijante s atomskim sabiranjem i privatnom kopijom mreže po niti imale su duža vremena i drugačije kontrolne brojeve zbog redoslijeda sabiranja. [Mjerenja eksperimenata](../02-Tabela-rezultata.md)

## Završno AMD uProf profiliranje

Tri nova snimanja na R2, za `fa61bb3` u režimu OpenMP + SIMD, koriste četiri niti, 128×128 i po deset pokretanja od 200 koraka. Korišten je AMD uProf CLI 5.3.521.0, Hotspots, `CPU_TIME` uz interval od 10 ms. Funkcije su mapirane s adresa na simbole originalnog GCC builda. `.text` sekcija snimane kopije ima isti SHA-256 kao original. [Postavke i kontrolni brojevi](profil-R2/postavke.csv)

| Verzija | Najskuplja funkcija | Medijan udjela CPU uzoraka |
|---|---|---:|
| `v0-naive` | `PressureSolver::solve` | 46,65% |
| `v1-sequential` | `FLIPSimulator::updateParticlePositions` | 47,23% |
| OpenMP + SIMD | `FLIPSimulator::updateParticlePositions` (OpenMP tijelo) | 55,58% |

Nakon optimizacije solvera advekcija je preuzela prvo mjesto i zadržala ga u sva tri završna snimanja (54,20–57,78%). U završnoj verziji slijede P2G (14,87%), G2P (9,00%) i solver (8,82%). CPU uzorci se zbrajaju kroz niti i predstavljaju udjele u svom procesu. Za poređenje trajanja koristi vremena mjerena bez profilera. [Raniji profili v0 i v1](../profili/dan-4-v1/poredjenje-hotspots.png), [medijani završnog profila](profil-R2/hotspots-R2.csv), [uProf izvještaj 1](profil-R2/sesija-1-uprof.csv), [izvještaj 2](profil-R2/sesija-2-uprof.csv), [izvještaj 3](profil-R2/sesija-3-uprof.csv)

Za ponavljanje na Windowsu pokreni iz korijena repozitorija. Skripta snima sesiju u `capture` i izvozi CSV izvještaj i tabelu funkcija u izabrani direktorij. Za više snimanja koristi po jedan izlazni direktorij za svako.

```powershell
./scripts/profile-uprof.ps1 -Exe output/bench-R2/build-openmp-simd/fluid_sim.exe `
  -OutputDirectory output/uprof-R2-sesija-1 -Threads 4 -Repeats 10
```

## Ispravnost i numerička tačnost

Svaka od 10 konfiguracija prošla je 11/11 testova. Ojačane su provjere raspodjele čestica i očuvanja P2G težina, poznatog PIC/FLIP rezultata za više vrijednosti miješanja, te analitički predvidivog pritiska i divergencije u maloj mreži. Na 128×128 i 256×256 za svaku od odabranih konfiguracija potvrđeno je svih 11 identičnih CSV kadrova (položaji i brzine) prema sekvencijalnom režimu. To uključuje SIMD, OpenMP s četiri niti i OpenMP + SIMD s četiri i osam niti. Kontrolne vrijednosti na 128×128 su `prosj_x=1.821539885`, `prosj_y=0.077361223` i kinetička energija `507.133683767`, kao u v0. [Testovi](testovi-R2.txt), [SHA-256 svih provjerenih kadrova](kadrovi-R2.csv)

Kontrolisani slučaj bez gravitacije provjerava da čestice iz mirovanja zadrže položaje i nulte brzine. U dam-break testu broj zauzetih ćelija pada sa 836 na 448, a broj čestica i ukupna P2G težina se čuvaju. Zauzete ćelije služe kao dijagnostika raspodjele i zavise od kretanja i grupisanja čestica.

Ispitana je i tačnost projekcije. U koracima 1, 80 i 200 eksperiment ponavlja projekciju nad istim poljem brzine za sva tri limita. Svaka Jacobi projekcija počinje s nultim pritiskom. Tolerancija je 10⁻⁴, a solver pri provjeri koristi relativni rezidual i relativnu promjenu pritiska. U tabeli je maksimalna apsolutna divergencija nakon projekcije. CSV uključuje i srednju divergenciju, apsolutni i relativni rezidual i status konvergencije.

| Korak | Prije projekcije | Limit 100 | Limit 200 | Limit 400 |
|---|---:|---:|---:|---:|
| 1 | 5,232000 | 0,613858 | 0,431104 | 0,300988 |
| 80 | 24,954552 | 0,225625 | 0,023414 | 0,002408 |
| 200 | 22,880413 | 0,269540 | 0,023311 | 0,001948 |

Limiti od 100 i 200 iteracija dosegnuti su u sva tri stanja prije konvergencije. Uz limit 400 solver je konvergirao nakon 300 iteracija u koracima 80 i 200. U prvom koraku relativni rezidual na 400 iteracija još je oko 0,0575. Referentni benchmark koristi 100 iteracija radi poređenja postojećih verzija. Podudaranje s v0 potvrđuje očuvanje rezultata pri toj postavci, a eksperiment pokazuje koliko tačnost zavisi od iteracijskog limita. [Svi numerički rezultati](jacobi-R2.csv)

## Ponavljanje i ostali računari

Glavna komanda za gradnju, testove i sve kombinacije nalazi se u [README-u projekta](../../../README.md#ponovljiva-mjerenja). Koristi zasebnu oznaku i CSV za svaki računar. Ovdje su nova mjerenja za R2. [Ranija mjerenja R1 i R2](../02-Tabela-rezultata.md) ostaju uz svoje postavke i commitove. Zajednički [historijski CSV](../../../benchmarks/reference.csv) nema dovoljnu identifikaciju računara i builda u svakom redu. Za poređenje režima koristi CSV s metapodacima iz ove evaluacije.
