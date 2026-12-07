# Završna evaluacija

Na računaru R2, na referentnoj mreži 128×128, medijan je 2,269 ms/korak u sekvencijalnom režimu i 1,550 ms/korak uz OpenMP + SIMD s osam niti. To je **1,46× ubrzanje na istom kodu**. Svih 90 mjernih serija dalo je iste kontrolne brojeve za svoju mrežu.

![Vrijeme od v0 do kombinovane verzije i skaliranje na tri mreže](slike/skaliranje-R2.png)

## R2 — od naivne do završne verzije

Svaki build ponovo je mjeren bez profilera na R2, AMD Ryzen 5 3500U (4 jezgre, 8 logičkih niti), Windows 10 i GCC 16.2.0 iz MSYS2 UCRT64. Ulaz je 128×128, 200 koraka, seed 42 i 13 137 čestica. Tri serije po pet ponavljanja izvedene su izmjeničnim redoslijedom. Medijan u tabeli je medijan triju serija. Raspon obuhvata najniži i najviši medijan serije. [Pojedinačne serije](../benchmarks/R2/zavrsna-evaluacija/historija-R2.csv)

| Verzija | Commit | Niti | Medijan (ms/korak) | Raspon (ms/korak) | Ubrzanje prema v0 |
|---|---|---:|---:|---:|---:|
| `v0-naive` | `a1865ad` | 1 | 6,971 | 6,847–7,536 | 1,00× |
| `v1-sequential` | `0f63305` | 1 | 2,313 | 2,292–2,330 | 3,01× |
| `v2-sequential` | `7cfe8bc` | 1 | 2,212 | 2,129–2,304 | 3,15× |
| OpenMP + SIMD | `fa61bb3` | 4 | 1,497 | 1,427–1,512 | 4,66× |

Prva tri reda koriste izvorne buildove `RelWithDebInfo -O2` i dijagnostiku iz tih commitova. Završni build koristi `-O3 -march=native -ffp-contract=off -fopenmp` i preskače dijagnostičke redukcije tokom mjerenja. Historijsko ubrzanje zato obuhvata promjene koda, kompajlerskih opcija i dijagnostike. Efekat pojedinog režima mjeri se ispod na jednom commitu.

[Konkretne izmjene u kodu od v0 do v1](verzije.md#od-v0-do-v1) i [od v1 do v2](verzije.md#od-v1-do-v2).

## R2 — četiri režima na istom commitu

Mjeren je `fa61bb3` u režimu `RelWithDebInfo`, uz `-O3 -march=native -ffp-contract=off`, fiksni seed 42, 200 koraka i `OMP_DYNAMIC=FALSE`. Pet ponavljanja čini seriju, a svaka konfiguracija ima tri serije. Vrijeme je medijan u ms po koraku. U CSV-u su i rasponi, ubrzanje prema sekvencijalnom režimu, skaliranje prema jednoj niti iste varijante i efikasnost skaliranja. [90 serija s metapodacima](../benchmarks/R2/zavrsna-evaluacija/mjerenja-R2.csv), [30 sažetih rezultata](../benchmarks/R2/zavrsna-evaluacija/skaliranje-R2.csv)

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
- Na 128×128 OpenMP + SIMD ima 1,41× ubrzanje sa četiri i 1,46× sa osam niti prema sekvencijalnom režimu. Osam niti ima malo niži medijan, a rasponi s četiri i osam niti se preklapaju.
- Na 256×256 OpenMP režim s osam niti ima najniži medijan (1,67×), a kombinovani režim na osam niti ima 1,60× ubrzanje prema sekvencijalnom. Rasponi ova dva režima se preklapaju. SIMD efekat zavisi od mreže i broja niti.

GCC izvještaji potvrđuju vektorizovane petlje u simulaciji. [SIMD](../benchmarks/R2/zavrsna-evaluacija/gcc-simd-R2.txt), [OpenMP + SIMD](../benchmarks/R2/zavrsna-evaluacija/gcc-openmp-simd-R2.txt)

## R1 — ranija mjerenja

Na AMD Ryzen 5 5500H rađeno je početno profiliranje i više OpenMP eksperimenata na 128×128. Tabela prikazuje ranije rezultate koji imaju oznaku R1 u izvještaju. Završna matrica za četiri režima dostupna je za R2.

| Build | Commit | Niti | Vrijeme (ms/korak) |
|---|---|---:|---:|
| `v0-naive` | `a1865ad` | 1 | 4,630 |
| Bez OpenMP-a | `f0db1ee` | 1 | 1,386 |
| Rani OpenMP, transfer i solver | `f0db1ee` | 1 | 1,461 |
| Rani OpenMP, transfer i solver | `f0db1ee` | 4 | 4,496 |

Na istom ranijem OpenMP buildu četiri niti imale su duže vrijeme od jedne. Analiza tog eksperimenta upućuje na trošak solvera. [Svi historijski redovi s oznakom računara](arhiva/historijska-evaluacija.md#tabela)

## Šta se izvršava na više niti

Na 128×128 i 256×256 niti dijele grid-to-particle interpolaciju i RK2 advekciju. Jacobi sweep se dijeli tek kada ima najmanje **65 536 aktivnih ćelija pritiska**. Na 128×128 ih ukupno može biti najviše 16 384, a i na 256×256 ima manje od 65 536 unutrašnjih ćelija. Zasebne petlje nad cijelom mrežom prelaze na više niti kod najmanje 262 144 ukupne ćelije. Prijavljeni broj niti je veličina OpenMP tima provjerena izvan mjerenog intervala. Pragovi odlučuju gdje ga simulacija koristi. [Kod solvera](../src/PressureSolver.cpp), [petlje po česticama](../src/FLIPSimulator.cpp)

Jacobi u paralelnoj grani zadržava isti tim kroz sve iteracije. Svaki sweep ima barijeru jer naredna iteracija čita rezultate prethodne. Provjera konvergencije dodaje redukciju i sinhronizaciju. Raniji eksperiment pokazao je usporenje s paralelnim solverom na referentnom ulazu, pa trenutni kod na manjim mrežama koristi jednu nit za solver i SIMD kada ga build uključuje. Zasebna kontrola solvera na sintetičkoj mreži 384×384 sa 145 924 aktivne ćelije dala je identična polja pritiska i brzine s jednom i četiri niti. [Raniji OpenMP eksperimenti](arhiva/historijska-evaluacija.md#raniji-openmp-eksperimenti), [kontrola solvera](../benchmarks/R2/zavrsna-evaluacija/jacobi-large.txt)

P2G akumulacija ostaje serijska. Ranije varijante s atomskim sabiranjem i privatnom kopijom mreže po niti imale su duža vremena i drugačije kontrolne brojeve zbog redoslijeda sabiranja. [Mjerenja P2G eksperimenata](arhiva/historijska-evaluacija.md#raniji-openmp-eksperimenti)

## Završno AMD uProf profiliranje

Svaki red tabele sažima tri snimanja na R2, na mreži 128×128 i uz deset pokretanja od 200 koraka po snimanju. Serijske verzije koriste jednu nit i GCC `RelWithDebInfo -O2`. Završni profil koristi četiri niti i OpenMP + SIMD build commita `fa61bb3`. Snimanja koriste AMD uProf CLI 5.3.521.0, Hotspots i `CPU_TIME` s intervalom od 10 ms. Funkcije su mapirane s adresa na simbole originalnog GCC builda. `.text` sekcija snimane kopije ima isti SHA-256 kao original.

| Verzija | Najskuplja funkcija | Medijan udjela CPU uzoraka |
|---|---|---:|
| `v0-naive` | `PressureSolver::solve` | 46,65% |
| `v1-sequential` | `FLIPSimulator::updateParticlePositions` | 47,23% |
| `v2-sequential` (`7cfe8bc`) | `FLIPSimulator::updateParticlePositions` | 51,48% |
| OpenMP + SIMD | `FLIPSimulator::updateParticlePositions` (OpenMP tijelo) | 55,58% |

Advekcija je preuzela prvo mjesto u v1 i ostala na vrhu u sva tri v2 snimanja (46,40–52,31%) i u završnom buildu (54,20–57,78%). U v2 su iza advekcije P2G (13,32%), G2P (11,84%) i solver (10,69%). U završnom buildu njihovi udjeli su 14,87%, 9,00% i 8,82%. CPU uzorci se zbrajaju kroz niti i predstavljaju udjele u svom procesu. Za poređenje trajanja koristi vremena mjerena bez profilera.

- R2, Dan 4 — [medijani v0](../profiles/R2/dan-4/hotspots-v0-naive.csv), [medijani v1](../profiles/R2/dan-4/hotspots-v1-sequential.csv), [sva snimanja](../profiles/R2/dan-4/snimanja.csv) i [graf poređenja](slike/uprof-v0-v1-R2.png).
- R2, `v2-sequential` — [medijani funkcija](../profiles/R2/v2-sequential/hotspots-R2.csv), [postavke i kontrolni brojevi](../profiles/R2/v2-sequential/postavke.csv) te uProf izvozi [sesije 1](../profiles/R2/v2-sequential/sesija-1-uprof.csv), [sesije 2](../profiles/R2/v2-sequential/sesija-2-uprof.csv) i [sesije 3](../profiles/R2/v2-sequential/sesija-3-uprof.csv).
- R2, završni build — [medijani funkcija](../profiles/R2/zavrsna-evaluacija/hotspots-R2.csv), [postavke i kontrolni brojevi](../profiles/R2/zavrsna-evaluacija/postavke.csv) te uProf izvozi [sesije 1](../profiles/R2/zavrsna-evaluacija/sesija-1-uprof.csv), [sesije 2](../profiles/R2/zavrsna-evaluacija/sesija-2-uprof.csv) i [sesije 3](../profiles/R2/zavrsna-evaluacija/sesija-3-uprof.csv).
- R1, početni v0 — solver je imao 52,6% uzorkovanog CPU vremena u zasebnom snimanju. [Izvorni uProf izvoz](../profiles/R1/v0-naive/report.csv), [tabela funkcija](arhiva/historijska-evaluacija.md#profil-v0-naive-top-5-funkcija).

[Komanda za ponavljanje uProf profila](metodologija.md#amd-uprof)

## Ispravnost i numerička tačnost

Svaka od 10 konfiguracija prošla je 11/11 testova na `e90b1cf`, koji dodaje provjeru fluida u mirovanju. Ojačane su provjere raspodjele čestica i očuvanja P2G težina, poznatog PIC/FLIP rezultata za više vrijednosti miješanja, te analitički predvidivog pritiska i divergencije u maloj mreži. Na 128×128 i 256×256 za svaku od odabranih konfiguracija potvrđeno je svih 11 identičnih CSV kadrova (položaji i brzine) prema sekvencijalnom režimu. To uključuje SIMD, OpenMP s četiri niti i OpenMP + SIMD s četiri i osam niti. Kontrolne vrijednosti na 128×128 su `prosj_x=1.821539885`, `prosj_y=0.077361223` i kinetička energija `507.133683767`, kao u v0. [Testovi](../benchmarks/R2/zavrsna-evaluacija/testovi-R2.txt), [SHA-256 svih provjerenih kadrova](../benchmarks/R2/zavrsna-evaluacija/kadrovi-R2.csv)

Kontrolisani slučaj bez gravitacije provjerava da čestice iz mirovanja zadrže položaje i nulte brzine. U dam-break testu broj zauzetih ćelija pada sa 836 na 448, a broj čestica i ukupna P2G težina se čuvaju. Zauzete ćelije služe kao dijagnostika raspodjele i zavise od kretanja i grupisanja čestica.

Ispitana je i tačnost projekcije. U koracima 1, 80 i 200 eksperiment ponavlja projekciju nad istim poljem brzine za sva tri limita. Svaka Jacobi projekcija počinje s nultim pritiskom. Tolerancija je 10⁻⁴, a solver pri provjeri koristi relativni rezidual i relativnu promjenu pritiska. U tabeli je maksimalna apsolutna divergencija nakon projekcije. CSV uključuje i srednju divergenciju, apsolutni i relativni rezidual i status konvergencije.

| Korak | Prije projekcije | Limit 100 | Limit 200 | Limit 400 |
|---|---:|---:|---:|---:|
| 1 | 5,232000 | 0,613858 | 0,431104 | 0,300988 |
| 80 | 24,954552 | 0,225625 | 0,023414 | 0,002408 |
| 200 | 22,880413 | 0,269540 | 0,023311 | 0,001948 |

Limiti od 100 i 200 iteracija dosegnuti su u sva tri stanja prije konvergencije. Uz limit 400 solver je konvergirao nakon 300 iteracija u koracima 80 i 200. U prvom koraku relativni rezidual na 400 iteracija još je oko 0,0575. Referentni benchmark koristi 100 iteracija radi poređenja postojećih verzija. Podudaranje s v0 potvrđuje očuvanje rezultata pri toj postavci, a eksperiment pokazuje koliko tačnost zavisi od iteracijskog limita. [Svi numerički rezultati](../benchmarks/R2/zavrsna-evaluacija/jacobi-R2.csv)

## Ponavljanje i ostali računari

Komande za gradnju, testove i benchmark su u [metodologiji](metodologija.md#sva-mjerenja-jednom-komandom). Za svaki računar koristi zasebnu oznaku i izlazni direktorij. U [arhivi](arhiva/README.md) su raniji eksperimenti, uključujući mjerenja Dana 5 na R2 za `5e29db4`. [Stari zbirni CSV](../benchmarks/arhiva/reference.csv) za dio redova nema potpunu identifikaciju računara i builda.
