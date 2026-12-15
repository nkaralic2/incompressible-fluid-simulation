# Izvještaj: koliko je paralelna verzija brža od serijske

## Sažetak

Mjerenje na AMD Ryzen 5 5600X (6 fizičkih jezgara, 12 logičkih niti), commit `7a3d9e0` (grana `optimization/g2p-advection`, G2P i RK2 advekcija fuzirani), pokazuje da je **paralelna verzija brža od serijske na većim mrežama**. Poređena je serijska verzija (`sequential`, 1 nit) s najbržom paralelnom konfiguracijom (`openmp-simd`, 12 niti); manja vremena znače bržu simulaciju.

| Mreža | Serijski (ms/korak) | Paralelno, 12 niti (ms/korak) | Ubrzanje | Smanjenje vremena |
|---|---:|---:|---:|---:|
| 64×64 | 0,279 | 0,298 | 0,93× | 7,0% sporije |
| 128×128 | 1,156 | 0,559 | 2,07× | 51,7% |
| 256×256 | 5,363 | 2,095 | 2,56× | 60,9% |

- Na **128×128** paralelna verzija je **2,07× brža** (vrijeme kraće za 51,7%).
- Na **256×256** paralelna verzija je **2,56× brža** (vrijeme kraće za 60,9%).
- Na **64×64** paralelna verzija **nije brža**: 0,93× znači da je oko 7% sporija, jer je posla premalo da bi se isplatila koordinacija niti.

## Skaliranje po broju niti – 128×128

Ubrzanje = serijsko vrijeme / paralelno vrijeme (veće je brže).

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje |
|---:|---:|---:|---:|---:|
| 1 | 1,179 | 0,98× | 1,200 | 0,96× |
| 2 | 0,861 | 1,34× | 0,863 | 1,34× |
| 4 | 0,667 | 1,73× | 0,656 | 1,76× |
| 6 | 0,612 | 1,89× | 0,593 | 1,95× |
| 8 | 0,610 | 1,89× | 0,588 | 1,97× |
| 10 | 0,593 | 1,95× | 0,575 | 2,01× |
| 12 | 0,588 | 1,97× | 0,559 | 2,07× |

Serijska referenca (`sequential`, 1 nit): 1,156 ms/korak.

## Skaliranje po broju niti – 256×256

Ubrzanje = serijsko vrijeme / paralelno vrijeme (veće je brže).

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje |
|---:|---:|---:|---:|---:|
| 1 | 5,421 | 0,99× | 5,507 | 0,97× |
| 2 | 3,908 | 1,37× | 3,883 | 1,38× |
| 4 | 2,825 | 1,90× | 2,790 | 1,92× |
| 6 | 2,541 | 2,11× | 2,344 | 2,29× |
| 8 | 2,401 | 2,23× | 2,263 | 2,37× |
| 10 | 2,250 | 2,38× | 2,129 | 2,52× |
| 12 | 2,178 | 2,46× | 2,095 | 2,56× |

Serijska referenca (`sequential`, 1 nit): 5,363 ms/korak.

## Skaliranje po broju niti – 64×64

Ubrzanje = serijsko vrijeme / paralelno vrijeme (veće je brže).

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje |
|---:|---:|---:|---:|---:|
| 1 | 0,284 | 0,98× | 0,299 | 0,93× |
| 2 | 0,285 | 0,98× | 0,298 | 0,94× |
| 4 | 0,286 | 0,97× | 0,301 | 0,93× |
| 6 | 0,286 | 0,98× | 0,300 | 0,93× |
| 8 | 0,287 | 0,97× | 0,300 | 0,93× |
| 10 | 0,294 | 0,95× | 0,299 | 0,93× |
| 12 | 0,285 | 0,98× | 0,298 | 0,93× |

Serijska referenca (`sequential`, 1 nit): 0,279 ms/korak.

## Postavke i pouzdanost

Benchmark je pokrenut na Windowsu, uz GCC 16.2.0 (MSYS2 UCRT64) i `RelWithDebInfo` build. Svaka mreža koristi seed 42, 200 koraka i 3 serije po 5 ponavljanja; testirani su 1, 2, 4, 6, 8, 10 i 12 niti uz `OMP_DYNAMIC=FALSE`. Prikazana su medijana serija u ms/korak. Testovi su prošli 11/11, a kontrolne vrijednosti su jednake između mjerenja.

## Tumačenje

- Ubrzanje raste s veličinom mreže jer veća mreža ima više čestica i više posla koji se može raspodijeliti na niti.
- Faze P2G i rješavanje pritiska ostaju serijske na ovim mrežama (pragovi paralelizacije nisu dostignuti), pa one ograničavaju ukupno ubrzanje (Amdahlov zakon). Procesor ima i samo 6 fizičkih jezgara, pa 12 niti dijeli ista jezgra.
- Korist se zasićuje: na 128×128 prelazak s 6 na 12 niti donosi samo nekoliko procenata.


Benchmark je izmjeren na commitu `7a3d9e0`.