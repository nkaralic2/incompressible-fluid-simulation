# Izvještaj: ubrzanje paralelne i vektorizovane verzije prema serijskoj

## Sažetak

Mjerenje na AMD Ryzen 7 5800H (laptop Lenovo Legion 5, 8 fizičkih jezgara, 16 logičkih niti), Windows 11, GCC 14.2.0 (MinGW-Builds), `RelWithDebInfo`, commit `f9642b4` (čisto stanje, `lokalne_izmjene = False`). Poređena su sva četiri režima: `sequential`, `simd` (samo vektorizacija, 1 nit), `openmp` (samo niti) i `openmp-simd` (niti + vektorizacija, uključujući AVX2 normalizaciju u P2G-u). Manja vremena znače bržu simulaciju.


- **Paralelna verzija je brža na većim mrežama:** 2,16× na 128×128 i 2,78× na 256×256 (12 niti).
- **Na 64×64 nema ubrzanja** (1,01×, u okviru šuma), jer se OpenMP tamo uopće ne pokreće (3.225 čestica < prag od 4.096).

| Mreža | Serijski (ms/korak) | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti | Ubrzanje (OpenMP + SIMD) | Smanjenje vremena |
|---|---:|---:|---:|---:|---:|---:|
| 64×64 | 0,697 | 0,688 (1,01×) | 0,689 (1,01×) | 0,688 (1,01×) | 1,01× | 1,4% kraće |
| 128×128 | 2,899 | 2,880 (1,01×) | 1,353 (2,14×) | 1,342 (2,16×) | 2,16× | 53,7% kraće |
| 256×256 | 13,525 | 13,320 (1,02×) | 4,955 (2,73×) | 4,862 (2,78×) | 2,78× | 64,1% kraće |

Ubrzanje = `T_sekv / T_režim` za istu mrežu. Vrijednosti u zagradama su ubrzanje prema serijskom režimu.

## Efekat vektorizacije po fazama

Vrijeme po koraku (ms) iz zasebnog faznog prolaza; u zagradi je ubrzanje faze prema istoj fazi u serijskom režimu.

**128×128**

| Faza | Udio u serijskom | Serijski | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti |
|---|---:|---:|---:|---:|---:|
| P2G | 20,4% | 0,590 | 0,559 (1,06×) | 0,577 (1,02×) | 0,548 (1,08×) |
| Gravitacija | 1,0% | 0,029 | 0,029 (0,99×) | 0,028 (1,01×) | 0,028 (1,01×) |
| Pritisak | 13,1% | 0,379 | 0,400 (0,95×) | 0,391 (0,97×) | 0,395 (0,96×) |
| G2P + advekcija | 65,5% | 1,895 | 1,898 (1,00×) | 0,354 (5,36×) | 0,354 (5,36×) |

**256×256**

| Faza | Udio u serijskom | Serijski | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti |
|---|---:|---:|---:|---:|---:|
| P2G | 16,9% | 2,277 | 2,168 (1,05×) | 2,225 (1,02×) | 2,128 (1,07×) |
| Gravitacija | 0,8% | 0,112 | 0,116 (0,97×) | 0,111 (1,02×) | 0,111 (1,01×) |
| Pritisak | 9,3% | 1,252 | 1,238 (1,01×) | 1,211 (1,03×) | 1,200 (1,04×) |
| G2P + advekcija | 73,0% | 9,842 | 9,851 (1,00×) | 1,430 (6,88×) | 1,416 (6,95×) |

Advekcija se ne mjeri zasebno jer je fuzirana s G2P; njena kolona u CSV-u je 0 i ne znači da je faza trajala nula.

Šta tabele pokazuju:

- **G2P + advekcija je dominantna faza** (55% na 64×64, 66% na 128×128, 73% na 256×256) i jedina koja se skalira s nitima: 5,36× na 128×128 i 6,95× na 256×256 s 12 niti.
- **`omp simd` na G2P petlji ne daje ništa:** `simd` na jednoj niti je 1,00× u obje veće mreže. Petlja po čestici ima uzorkovanje polja s nasumičnim pristupom memoriji, grananja pri sudaru sa zidom i unutrašnju petlju s promjenjivim brojem podkoraka, pa je za SIMD nepogodna. To je tumačenje iz koda; mjerenje potvrđuje samo da dobitka nema.
- **P2G dobija 5–8%** u svim režimima s vektorizacijom (1,05–1,06× u `simd`, 1,07–1,08× u `openmp-simd` na 12 niti, na obje veće mreže). To je jedina faza gdje je AVX2 normalizacija vidljiva. Dominira serijska akumulacija (scatter), pa je ukupni efekat mali.
- **Gravitacija i pritisak** su unutar ±6% u svim režimima, dakle bez stvarne razlike. Faza gravitacije je ispod 1% ukupnog vremena.
- Rješavač pritiska ostaje serijski na ovim mrežama (u ovim podacima nema ubrzanja ni kod 12 niti).

## Skaliranje po broju niti – 128×128

Ubrzanje = serijsko vrijeme / paralelno vrijeme (veće je brže). Serijska referenca: 2,899 ms/korak.

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje | Efikasnost (OpenMP + SIMD) |
|---:|---:|---:|---:|---:|---:|
| 1 | 2,871 | 1,01× | 2,827 | 1,03× | 1,00 |
| 2 | 2,080 | 1,39× | 2,057 | 1,41× | 0,69 |
| 4 | 1,599 | 1,81× | 1,575 | 1,84× | 0,45 |
| 6 | 1,443 | 2,01× | 1,418 | 2,04× | 0,33 |
| 8 | 1,428 | 2,03× | 1,408 | 2,06× | 0,25 |
| 10 | 1,400 | 2,07× | 1,358 | 2,14× | 0,21 |
| 12 | 1,353 | 2,14× | 1,342 | 2,16× | 0,18 |

## Skaliranje po broju niti – 256×256

Serijska referenca: 13,525 ms/korak.

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje | Efikasnost (OpenMP + SIMD) |
|---:|---:|---:|---:|---:|---:|
| 1 | 13,150 | 1,03× | 13,105 | 1,03× | 1,00 |
| 2 | 10,443 | 1,30× | 9,095 | 1,49× | 0,72 |
| 4 | 6,765 | 2,00× | 6,658 | 2,03× | 0,49 |
| 6 | 5,844 | 2,31× | 5,801 | 2,33× | 0,38 |
| 8 | 5,759 | 2,35× | 5,319 | 2,54× | 0,31 |
| 10 | 5,440 | 2,49× | 5,085 | 2,66× | 0,26 |
| 12 | 4,955 | 2,73× | 4,862 | 2,78× | 0,22 |

## Skaliranje po broju niti – 64×64

Serijska referenca: 0,697 ms/korak.

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje | Efikasnost (OpenMP + SIMD) |
|---:|---:|---:|---:|---:|---:|
| 1 | 0,708 | 0,98× | 0,688 | 1,01× | 1,00 |
| 2 | 0,687 | 1,01× | 0,679 | 1,03× | 0,51 |
| 4 | 0,687 | 1,02× | 0,682 | 1,02× | 0,25 |
| 6 | 0,694 | 1,01× | 0,687 | 1,02× | 0,17 |
| 8 | 0,694 | 1,00× | 0,683 | 1,02× | 0,13 |
| 10 | 0,691 | 1,01× | 0,684 | 1,02× | 0,10 |
| 12 | 0,689 | 1,01× | 0,688 | 1,01× | 0,08 |

Efikasnost je `(T_1 / T_p) / p` za isti režim, gdje je `T_1` vrijeme tog režima s jednom niti. Na 64×64 su sva vremena praktično ista za sve brojeve niti, jer se OpenMP tim ne pokreće.

## Tumačenje

- **Amdahlov zakon dobro opisuje granicu.** Samo G2P + advekcija je paralelna; P2G, gravitacija i pritisak ostaju serijski (pragovi nisu dostignuti: cijela mreža traži 262.144 ćelije, a 256×256 ima 65.536). Udio paralelne faze je 65,5% na 128×128 i 73,0% na 256×256, što daje teorijski maksimum 2,50× odnosno 3,02× na 12 niti. Izmjereno je 2,16× i 2,78×, dakle oko 86% i 92% granice.
- **Ubrzanje raste s veličinom mreže** jer je udio paralelne faze veći (55% → 66% → 73%).
- **Korist se zasićuje:** na 128×128 prelazak s 6 na 12 niti donosi 5–6% (2,04× → 2,16×), a efikasnost pada na 0,18.
- **Najveći prostor za dalje ubrzanje je serijski dio**, prvenstveno P2G (17–20% vremena) i zatim pritisak. Dalje vektorizovanje G2P petlje ne obećava ništa na osnovu ovih mjerenja.

## Postavke i pouzdanost

Windows 11, GCC 14.2.0 (MinGW-Builds), `RelWithDebInfo`. Svaka mreža koristi seed 42, 200 koraka i 3 serije po 5 ponavljanja; testirani su 1, 2, 4, 6, 8, 10 i 12 niti uz `OMP_DYNAMIC=FALSE`. Prikazani su medijani serija u ms/korak. Build opcije u CSV-ovima odgovaraju ispravljenoj vektorizaciji (automatska vektorizacija isključena u sva četiri režima, AVX2 normalizacija u P2G-u u `simd` i `openmp-simd`).

Šum je primjetan, jer je ovo laptop procesor: raspon između serija je ispod 2% u 40% konfiguracija. Najveća odstupanja imaju `openmp` na 64×64 s 8 niti (37%), `openmp` na 64×64 s 2 niti (19%), `openmp-simd` na 128×128 sa 6 niti (14%) i nekoliko konfiguracija na 256×256 s 2 do 4 niti (oko 13%). Razlike manje od oko 3% između režima (naročito `openmp` prema `openmp-simd`) ne treba tumačiti kao stvarne.

## Napomene

- Procesor ima 16 logičkih niti, a mjereno je najviše 12. Ubrzanje na 16 niti nije poznato.
- Ova mjerenja su na drugom računaru i s drugim kompajlerom nego raniji rezultati (Ryzen 5 5600X, GCC 16.2.0), pa se apsolutna vremena ne mogu direktno porediti (5800H je ovdje oko 2,5× sporiji po koraku). Poređenje je smisleno samo kao omjer unutar iste serije.
- Usporavanje G2P faze od oko 7% s `simd`, koje se vidjelo u ranijim mjerenjima, ovdje se ne pojavljuje. Ranija mjerenja su imala uključenu automatsku vektorizaciju u `simd` režimima, a ova je nemaju. To je moguće objašnjenje, ali nije dokazano, jer se promijenio i računar i kompajler.

Benchmark je izmjeren na commitu `f9642b4`.