# Verzije i optimizacije

Razvojni koraci imaju svoje commitove. Završni režimi su konfiguracije builda istog koda. [Mjerenja po verzijama i režimima](rezultati.md)

| Razvojni korak | Tag ili oznaka | Commit | Promjena |
|---|---|---|---|
| v0 | `v0-naive` | `a1865ad` | Početni PIC/FLIP simulator s MAC mrežom i Jacobi solverom. |
| v1 | `v1-sequential` | `0f63305` | Periodična provjera reziduala, lista aktivnih ćelija, ponovna upotreba interpolacijskih indeksa i bafera za ekstrapolaciju. |
| v2 | `v2-sequential` | `7cfe8bc` | Manje dijagnostičkih prolaza kroz mrežu i obrada graničnih uslova uz rubove. |
| OpenMP i SIMD na `main` | Historijsko mjerenje Dana 5 | `5e29db4` | Završena paralelizacija odabranih petlji i uvedeni pragovi za raspodjelu rada. |
| Ponovljivi završni režimi | `FLUID_BENCHMARK_MODE` | `fa61bb3` | Četiri imenovane CMake konfiguracije, mjerenja skaliranja i eksperiment konvergencije. |

`V1`, `V2` i `V3` su tagovi izdvojenih eksperimenata sa solverom. Zajednički `v1-sequential` uključuje solver iz `V2`. Lokalni tag `v2-sequential` označava zajednički sekvencijalni kod na `7cfe8bc`. Taj commit se može koristiti za reprodukciju pri kloniranju s GitHuba. [Validacija sekvencijalnog v2](arhiva/dan-5.md#validacija-v2)

## Kako je profil vodio optimizacije

### Od v0 do v1

Na R2 je u početnom profilu `PressureSolver::solve` imao najviše CPU uzoraka (46,65%). Interpolacije `interpolateU` i `interpolateV` također su bile među najskupljim funkcijama. Sljedeće izmjene čine zajednički `v1-sequential`. [uProf rezultati](rezultati.md#završno-amd-uprof-profiliranje), [diff v0 → v1](https://github.com/nkaralic2/incompressible-fluid-simulation/compare/a1865ad...0f63305)

| Funkcija | U v0 | U v1 |
|---|---|---|
| `PressureSolver::solve()` | Za svaku Jacobi iteraciju obilazi unutrašnjost mreže, provjerava tipove susjeda i u dodatnom prolazu računa rezidual. | Jednom po projekciji izgradi listu fluidnih ćelija, izračuna desnu stranu jednačine i broj nečvrstih susjednih ćelija. Iteracije prolaze kroz tu listu. Rezidual i promjena pritiska provjeravaju se svakih **10 iteracija** i na kraju. |
| `gridToParticle()` | Za trenutne i prethodne brzine ponavlja izračun indeksa i težina interpolacije. | Izračuna po jedan skup indeksa i težina za komponente `u` i `v` i ponovo ih koristi za `uPrev` i `vPrev`. |
| `particleToGrid()` i `updateCellTypes()` | P2G zasebno računa indekse i težine uz provjere granica. Klasifikacija ćelija dijeli položaj veličinom ćelije. | P2G koristi već izračunate indekse i težine iz istih pomoćnih funkcija kao interpolacija. Klasifikacija množi položaj s prethodno sačuvanim `invDx`. |
| `extrapolateVelocities()` | Za svaki od tri sloja prolazi kroz cijela polja brzine i koristi privremene maske. | Nakon početnog pregleda u svakom sloju obilazi kandidate uz već popunjena lica. Maske i liste kandidata ponovo koristi iz bafera rezervisanih u konstruktoru. |
| `updateParticlePositions()` | RK2 advekcija poziva posebne funkcije interpolacije za početnu i srednju poziciju. | RK2 koristi zajedničke pomoćne funkcije `makeUStencil`, `makeVStencil` i `sampleField` direktno u petlji advekcije. |

U odvojenom eksperimentu s baferima potvrđen je pad s osam na nula alokacija po pozivu ekstrapolacije. Rasponi vremena cijele simulacije u tom eksperimentu su se preklapali. U ponovljenom benchmarku cijelog zajedničkog v1 na R2 medijan je pao sa **6,971 na 2,313 ms po koraku**. U njegovom uProf profilu najviše CPU uzoraka imala je advekcija (47,23%). [Eksperiment s baferima](arhiva/historijska-evaluacija.md#dan-3--mreža-i-alokacije), [mjerenje v0 i v1](rezultati.md#r2--od-naivne-do-završne-verzije)

Eksperimentalni tag `V3` ispituje red-black Gauss–Seidel i daje drugačije kontrolne brojeve pri istom limitu iteracija. Zajednički v1 koristi Jacobi iz eksperimentalnog taga `V2`. [Analiza uskih grla](arhiva/Dan2_Uska_Grla.pdf), [izvještaj o optimizacijama](arhiva/optimizacijaRez.pdf)

### Od v1 do v2

`v2-sequential` smanjuje rad oko projekcije pritiska. Promjene u ovom prelazu su u simulatoru. Jacobi proračun je u istom kodu solvera kao u v1. [Diff v1 → v2](https://github.com/nkaralic2/incompressible-fluid-simulation/compare/0f63305...7cfe8bc)

| Funkcija | U v1 | U v2 |
|---|---|---|
| `solvePressure()` i `step()` | Simulator računa divergenciju prije poziva solvera, iako je solver već računa interno. Poslije projekcije računa je u `solvePressure()` pa ponovo u `step()` nakon primjene graničnih uslova. | Za izvještaj koristi divergenciju koju je solver već izračunao prije projekcije. Vrijednost poslije projekcije računa jednom, nakon primjene graničnih uslova, kad je dijagnostika uključena. |
| `run()` | Računanje dijagnostike odvija se na svakom koraku. | U običnom pokretanju dijagnostika se uključuje za prvi i zadnji korak te svaki 50. korak, kada se ispisuje napredak. |
| `applyBoundaryConditions()` | Obilazi cijela polja `u` i `v` i za svako lice provjerava ima li susjednu čvrstu ćeliju. | Normalne komponente brzine postavlja na nulu direktno uz zidove. Pošto su čvrste ćelije vanjski okvir, broj posjeta za granične uslove zavisi od obima mreže. |

U ponovljenom benchmarku na R2 medijan je pao sa **2,313 na 2,212 ms po koraku** (oko 4,3% manje vremena prema nezaokruženim vrijednostima). Na `v2-sequential` prošlo je 11/11 testova, a kontrolni brojevi i provjereni CSV kadrovi poklapaju se s v0 i v1. U v2 uProf profilu advekcija je i dalje imala najviše uzoraka (51,48%). [Mjerenje v1 i v2](rezultati.md#r2--od-naivne-do-završne-verzije), [validacija v2](arhiva/dan-5.md#validacija-v2), [profili](rezultati.md#završno-amd-uprof-profiliranje)

### Završni OpenMP i SIMD režimi

Završni kod raspoređuje G2P i RK2 advekciju po česticama kad ulaz pređe prag, a SIMD režimi vektorizuju petlje navedene u GCC izvještajima. Rane OpenMP probe pokazale su da sinhronizacija solvera može poništiti dobitak od paralelnih transfera na manjoj mreži. Varijante paralelnog P2G-a imale su viša vremena i promijenjene kontrolne brojeve. Zato se P2G akumulacija radi serijski, a Jacobi dijeli rad tek od 65 536 aktivnih ćelija. [Raniji OpenMP eksperimenti](arhiva/historijska-evaluacija.md#raniji-openmp-eksperimenti), [završno skaliranje](rezultati.md#r2--četiri-režima-na-istom-commitu)

## Model i raspored podataka

Svaki korak simulatora prenosi brzine s čestica na MAC mrežu, ekstrapolira brzine, primjenjuje gravitaciju i granične uslove, projektuje brzinu pomoću Jacobi solvera, vraća brzine na čestice uz PIC/FLIP miješanje i pomjera čestice pomoću RK2 advekcije. [Implementacija koraka](../src/FLIPSimulator.cpp)

Mrežna polja su ravni nizovi. Za dimenzije `NX × NY`, tri horizontalna polja imaju po `(NX + 1) × NY` vrijednosti, tri vertikalna po `NX × (NY + 1)`, a pritisak, njegova dva bafera i divergencija po `NX × NY`. Čestica sadrži četiri `float` polja za položaj i brzinu. To opisuje osnovna polja simulatora. Stvarno zauzeće uključuje maske, radne nizove solvera i kapacitet vektora. [Mreža](../include/Grid.hpp), [čestica](../include/Particle.hpp)
