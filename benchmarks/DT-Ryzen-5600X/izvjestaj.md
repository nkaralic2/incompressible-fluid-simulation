# Izvještaj o brzini serijske i paralelne simulacije

## Sažetak

Mjerenje je urađeno na trenutnom commitu `7a3d9e0` (grana `optimization/g2p-advection`), koji spaja G2P i RK2 advekciju u jedan prolaz. Na mreži 128×128 serijska simulacija trajala je **1,156 ms/korak**, a OpenMP + SIMD s 12 niti **0,559 ms/korak** — **2,07× brže** (51,7% kraće). Na mreži 256×256 rezultati su **5,363 ms/korak** serijski i **2,095 ms/korak** paralelno — **2,56× brže** (61,0% kraće). Na 64×64 paralelizacija nije pomogla: 12-nitna OpenMP + SIMD varijanta trajala je 0,298 ms/korak prema 0,279 ms/korak serijski.

| Mreža | Serijski, 1 nit (ms/korak) | OpenMP + SIMD, 12 niti (ms/korak) | Ubrzanje prema serijskom |
|---|---:|---:|---:|
| 64×64 | 0,279 | 0,298 | 0,93× |
| 128×128 | 1,156 | 0,559 | 2,07× |
| 256×256 | 5,363 | 2,095 | 2,56× |

## Postavke i pouzdanost

Benchmark je pokrenut na Windowsu, uz GCC 16.2.0 iz MSYS2 UCRT64 i `RelWithDebInfo` build. Svaka mreža koristi seed 42, 200 koraka i 3 serije po 5 ponavljanja. Testirani su 1, 2, 4, 6, 8, 10 i 12 niti, uz `OMP_DYNAMIC=FALSE`. Prikazana vremena su medijani serija u milisekundama po koraku. Svih 16 build/nit konfiguracija prošlo je 11/11 testova; skripta je provjerila jednake kontrolne vrijednosti između mjerenja.

Benchmark skripta je prilagođena da prihvati nulto zasebno vrijeme advekcije u fuziranom režimu. Izmjena je samo u validaciji i prikazu mjerenja; C++ simulacija je iz commita `7a3d9e0`.

## Fuzija faza i limit paralelizacije

U ovoj verziji advekcija se ne mjeri kao zasebna faza: njeno vrijeme ulazi u G2P. Zato je kolona advekcije u CSV-u označena kao nepodržana/neizmjerena, a ne kao faza koja je trajala nula. Na 256×256 sekvencijalno, fuzirana faza G2P traje **3,878 ms/korak**; stari rezultat s G2P od 0,491 ms i zasebnom advekcijom od 3,281 ms potiče od nefuzirane verzije i nije porediv s ovim CSV-om.

Praktična korist dodatnih niti opada pri većem broju niti, ali mjerenja ne pokazuju čvrstu granicu: na 128×128 OpenMP + SIMD vrijeme se smanjuje s 0,575 ms pri 10 nitima na 0,559 ms pri 12; na 256×256 s 2,141 na 2,095 ms. Važnije ograničenje je da nisu sve faze paralelne. P2G akumulacija ostaje serijska; petlje nad česticama koriste OpenMP iznad 4.096 čestica; paralelne petlje nad cijelom mrežom traže najmanje 262.144 ćelije; a Jacobi solver pritiska najmanje 65.536 aktivnih ćelija. Mreža 256×256 ima 65.536 ukupnih ćelija i najviše 53.504 čestice, pa pragovi za cijelu mrežu i solver nisu dostignuti. Fuzirani G2P + advekcija jeste paralelizovan na toj mreži, ali serijske faze ograničavaju ukupno ubrzanje. [Implementacija fuzije](../../src/FLIPSimulator.cpp) · [Pragovi solvera](../../src/PressureSolver.cpp)

## Podaci

- [Sažetak svih konfiguracija](summary.csv)
- [Medijani pojedinačnih serija](reference-all.csv)
- [Ponavljanja i fazna vremena](ponavljanja.csv)
- [Sažetak faza](faze.csv)
