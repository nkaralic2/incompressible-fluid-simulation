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

1. Početni profili izdvojili su solver i interpolaciju. Jacobi je zadržan uz rjeđu provjeru konvergencije i rad nad listom ćelija s fluidom. Red-black Gauss–Seidel je ispitan kao drugi algoritam i dao je drugačije kontrolne brojeve na istom limitu. [Analiza uskih grla](arhiva/Dan2_Uska_Grla.pdf), [izvještaj o optimizacijama](arhiva/optimizacijaRez.pdf)
2. U transferima se ponovno koriste indeksi i težine za trenutne i prethodne brzine. Ekstrapolacija koristi prethodno rezervisane maske. Time je u izdvojenom eksperimentu smanjen broj alokacija, a kontrolne vrijednosti i kadrovi su ostali isti. [Rezultati za transfere i bafere](arhiva/historijska-evaluacija.md#dan-3--mreža-i-alokacije)
3. Ponovni profil zajedničkog v1 izdvojio je advekciju. V2 je smanjio suvišan rad nad mrežom, a završni kod raspoređuje G2P i RK2 advekciju po česticama kada ulaz pređe prag. SIMD režimi vektorizuju petlje koje prijavljuje kompajler. [Završni profili i skaliranje](rezultati.md)
4. Rane OpenMP probe pokazale su da sinhronizacija solvera može poništiti dobitak od paralelnih transfera na manjoj mreži. Isprobane varijante paralelnog P2G-a imale su viša vremena i promijenjene kontrolne brojeve. Zato se P2G akumulacija radi serijski, a Jacobi dijeli rad tek od 65 536 aktivnih ćelija. [Raniji OpenMP eksperimenti](arhiva/historijska-evaluacija.md#raniji-openmp-eksperimenti)

## Model i raspored podataka

Svaki korak simulatora prenosi brzine s čestica na MAC mrežu, ekstrapolira brzine, primjenjuje gravitaciju i granične uslove, projektuje brzinu pomoću Jacobi solvera, vraća brzine na čestice uz PIC/FLIP miješanje i pomjera čestice pomoću RK2 advekcije. [Implementacija koraka](../src/FLIPSimulator.cpp)

Mrežna polja su ravni nizovi. Za dimenzije `NX × NY`, tri horizontalna polja imaju po `(NX + 1) × NY` vrijednosti, tri vertikalna po `NX × (NY + 1)`, a pritisak, njegova dva bafera i divergencija po `NX × NY`. Čestica sadrži četiri `float` polja za položaj i brzinu. To opisuje osnovna polja simulatora. Stvarno zauzeće uključuje maske, radne nizove solvera i kapacitet vektora. [Mreža](../include/Grid.hpp), [čestica](../include/Particle.hpp)
