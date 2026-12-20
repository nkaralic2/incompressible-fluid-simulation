# Izvještaj: ubrzanje paralelne i vektorizovane verzije prema serijskoj

## Sažetak

Mjerenje je izvršeno na procesoru AMD Ryzen 7 5800H (laptop Lenovo Legion 5, 8 fizičkih jezgara i 16 logičkih niti), operativnom sistemu Windows 11, uz GCC 14.2.0 (MinGW-Builds) i konfiguraciju `RelWithDebInfo`. Korišten je commit `f9642b4` (čisto stanje, `lokalne_izmjene = False`).

Poređena su četiri režima izvršavanja:

- `sequential` – serijska obrada;
- `simd` – vektorizacija na jednoj niti;
- `openmp` – paralelna obrada pomoću više niti;
- `openmp-simd` – kombinacija paralelizacije i vektorizacije, uključujući AVX2 normalizaciju u P2G fazi.

Manja vremena izvršavanja označavaju bolje performanse.

**Rezultati pokazuju da paralelizacija i vektorizacija zajedno doprinose poboljšanju performansi, pri čemu je najveći doprinos ostvaren paralelnom obradom.**

- Paralelna obrada ostvaruje ubrzanje od 2,16× na mreži 128×128 i 2,78× na mreži 256×256 uz 12 niti.
- Na mreži 64×64 ubrzanje je zanemarivo (1,01×), jer se OpenMP tamo ne pokreće zbog praga od 4.096 čestica.
- Vektorizacija ostvaruje dodatna poboljšanja. Samostalni SIMD režim postiže približno 1,01–1,02× ubrzanje, dok kombinacija OpenMP + SIMD ostvaruje dodatnih 0,1–2% u odnosu na OpenMP režim uz 12 niti.
- Najizraženiji doprinos vektorizacije vidljiv je u P2G fazi, gdje se postiže ubrzanje od 1,05–1,08×. Iako ova faza čini 17–20% ukupnog vremena koraka, njena optimizacija pozitivno doprinosi ukupnim performansama.

| Mreža | Serijski (ms/korak) | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti | Ubrzanje (OpenMP + SIMD) | Smanjenje vremena |
| ------- | ------------------- | -------------- | --------------- | ---------------------- | ------------------------ | ----------------- |
| 64×64 | 0,697 | 0,688 (1,01×) | 0,689 (1,01×) | 0,688 (1,01×) | 1,01× | 1,4% kraće |
| 128×128 | 2,899 | 2,880 (1,01×) | 1,353 (2,14×) | 1,342 (2,16×) | 2,16× | 53,7% kraće |
| 256×256 | 13,525 | 13,320 (1,02×) | 4,955 (2,73×) | 4,862 (2,78×) | 2,78× | 64,1% kraće |

Ubrzanje je izračunato kao odnos serijskog vremena i vremena odgovarajućeg režima izvršavanja: `T_sekv / T_režim`. Vrijednosti u zagradama predstavljaju ubrzanje u odnosu na serijski režim.

## Efekat vektorizacije po fazama

Vrijeme izvršavanja po koraku prikazano je za svaku fazu simulacije. U zagradama je navedeno ubrzanje faze u odnosu na odgovarajuću fazu u serijskom režimu.

### 128×128

| Faza | Udio u serijskom | Serijski | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti |
| --------------- | ---------------- | -------- | ------------- | --------------- | ---------------------- |
| P2G | 20,4% | 0,590 | 0,559 (1,06×) | 0,577 (1,02×) | 0,548 (1,08×) |
| Gravitacija | 1,0% | 0,029 | 0,029 (0,99×) | 0,028 (1,01×) | 0,028 (1,01×) |
| Pritisak | 13,1% | 0,379 | 0,400 (0,95×) | 0,391 (0,97×) | 0,395 (0,96×) |
| G2P + advekcija | 65,5% | 1,895 | 1,898 (1,00×) | 0,354 (5,36×) | 0,354 (5,36×) |

### 256×256

| Faza | Udio u serijskom | Serijski | SIMD, 1 nit | OpenMP, 12 niti | OpenMP + SIMD, 12 niti |
| --------------- | ---------------- | -------- | ------------- | --------------- | ---------------------- |
| P2G | 16,9% | 2,277 | 2,168 (1,05×) | 2,225 (1,02×) | 2,128 (1,07×) |
| Gravitacija | 0,8% | 0,112 | 0,116 (0,97×) | 0,111 (1,02×) | 0,111 (1,01×) |
| Pritisak | 9,3% | 1,252 | 1,238 (1,01×) | 1,211 (1,03×) | 1,200 (1,04×) |
| G2P + advekcija | 73,0% | 9,842 | 9,851 (1,00×) | 1,430 (6,88×) | 1,416 (6,95×) |

Advekcija se ne mjeri zasebno jer je spojena s G2P fazom. Njena kolona u CSV datoteci ima vrijednost 0, što ne znači da faza traje nula vremena.

### Analiza rezultata po fazama

- **G2P + advekcija predstavlja dominantnu fazu simulacije** i ostvaruje najveće ubrzanje zahvaljujući paralelnoj obradi. Na mrežama 128×128 i 256×256 postiže ubrzanje od 5,36× odnosno 6,95× uz 12 niti. Rezultati pokazuju da je raspodjela obrade između niti posebno efikasna u ovoj fazi.
- **Doprinos SIMD optimizacije zavisi od karakteristika pojedinačnih faza.** U G2P fazi glavno poboljšanje dolazi od paralelizacije, dok dodatna vektorizacija ne donosi značajnu promjenu ukupnog vremena. Na to mogu uticati karakteristike pristupa memoriji, grananja i promjenjiv broj podkoraka.
- **P2G ostvaruje najvidljivije poboljšanje zahvaljujući vektorizaciji**, s ubrzanjem od 5–8%. AVX2 normalizacija doprinosi efikasnijoj obradi ove faze.
- **Gravitacija i pritisak zadržavaju približno ista vremena izvršavanja** u različitim režimima. Njihov doprinos ukupnom vremenu i mogućnosti dodatnog ubrzanja zavise od veličine mreže i načina implementacije.

## Skaliranje po broju niti – 128×128

Ubrzanje je izračunato kao odnos serijskog vremena i paralelnog vremena. Veća vrijednost označava bolje performanse.

Serijska referenca: 2,899 ms/korak.

| Niti | OpenMP (ms/korak) | Ubrzanje | OpenMP + SIMD (ms/korak) | Ubrzanje | Efikasnost (OpenMP + SIMD) |
| ---- | ----------------- | -------- | ------------------------ | -------- | -------------------------- |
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
| ---- | ----------------- | -------- | ------------------------ | -------- | -------------------------- |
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
| ---- | ----------------- | -------- | ------------------------ | -------- | -------------------------- |
| 1 | 0,708 | 0,98× | 0,688 | 1,01× | 1,00 |
| 2 | 0,687 | 1,01× | 0,679 | 1,03× | 0,51 |
| 4 | 0,687 | 1,02× | 0,682 | 1,02× | 0,25 |
| 6 | 0,694 | 1,01× | 0,687 | 1,02× | 0,17 |
| 8 | 0,694 | 1,00× | 0,683 | 1,02× | 0,13 |
| 10 | 0,691 | 1,01× | 0,684 | 1,02× | 0,10 |
| 12 | 0,689 | 1,01× | 0,688 | 1,01× | 0,08 |

Efikasnost je izračunata formulom `(T_1 / T_p) / p`, gdje je `T_1` vrijeme izvršavanja s jednom niti, `T_p` vrijeme izvršavanja s p niti, a `p` broj niti. Na mreži 64×64 vremena su praktično ista za sve brojeve niti jer se OpenMP tim ne pokreće.

## Tumačenje

- **Amdahlov zakon objašnjava ograničenja ukupnog ubrzanja.** G2P + advekcija predstavlja paralelizovani dio simulacije, dok P2G, gravitacija i pritisak u ovom eksperimentu ostaju serijski. Udio paralelne faze iznosi 65,5% na mreži 128×128 i 73,0% na mreži 256×256, što daje teorijski maksimum ubrzanja od 2,50× odnosno 3,02× uz 12 niti. Izmjereno ubrzanje iznosi 2,16× i 2,78×, što predstavlja približno 86% i 92% teorijske granice.
- **Ubrzanje raste s veličinom mreže** jer paralelizovana faza zauzima sve veći udio ukupnog vremena izvršavanja. Njen udio raste sa 55% na 64×64, na 66% na 128×128 i 73% na 256×256.
- **Paralelizacija i vektorizacija imaju komplementarne uloge.** Paralelizacija omogućava raspodjelu računanja između više niti i ostvaruje najveći dio ukupnog ubrzanja. Vektorizacija dodatno optimizuje određene operacije unutar faza, posebno P2G, čime doprinosi poboljšanju ukupnih performansi.
- **Efekat vektorizacije zavisi od faze simulacije.** Najveći doprinos ostvaren je u P2G fazi, dok je u G2P fazi dominantan efekat paralelizacije. To pokazuje da različite faze simulacije imaju različite mogućnosti za optimizaciju.
- **Uočava se zasićenje skaliranja s povećanjem broja niti.** Na mreži 128×128 prelazak sa 6 na 12 niti donosi relativno malo dodatno ubrzanje, dok efikasnost paralelizacije opada. To je očekivano zbog serijskih dijelova programa i troškova koordinacije niti.
- **Prostor za dalju optimizaciju nalazi se prvenstveno u serijskim fazama**, posebno P2G i rješavanju pritiska. Njihova optimizacija mogla bi dodatno povećati ukupno ubrzanje simulacije.

## Postavke i pouzdanost mjerenja

Mjerenje je izvršeno na sljedećoj konfiguraciji:

- Procesor: AMD Ryzen 7 5800H, 8 fizičkih jezgara i 16 logičkih niti.
- Operativni sistem: Windows 11.
- Kompajler: GCC 14.2.0 (MinGW-Builds).
- Konfiguracija izgradnje: `RelWithDebInfo`.
- Commit: `f9642b4`.
- Veličine mreža: 64×64, 128×128 i 256×256.
- Broj niti: 1, 2, 4, 6, 8, 10 i 12.
- Seed: 42.
- Broj koraka simulacije: 200.
- Broj serija: 3, sa po 5 ponavljanja.
- Postavka `OMP_DYNAMIC=FALSE`.

Prikazane vrijednosti predstavljaju medijane vremena izvršavanja po koraku, izražene u milisekundama.

Opcije izgradnje u CSV datotekama odgovaraju korištenoj konfiguraciji vektorizacije. Automatska vektorizacija je isključena u sva četiri režima, dok je AVX2 normalizacija u P2G fazi uključena u režimima `simd` i `openmp-simd`.

Tokom mjerenja primijećene su određene varijacije u rezultatima, što je očekivano kod mjerenja na laptop procesoru. Raspon između serija je ispod 2% u 40% konfiguracija. Najveća odstupanja zabilježena su kod `openmp` režima na mreži 64×64 s 8 niti (37%) i 2 niti (19%), kod `openmp-simd` režima na mreži 128×128 sa 6 niti (14%) te kod nekoliko konfiguracija na mreži 256×256 s 2 do 4 niti (oko 13%).

Razlike manje od približno 3% između pojedinih režima potrebno je tumačiti oprezno jer mogu biti posljedica varijacija u mjerenju. Ipak, rezultati pokazuju pozitivan trend kombinovanja paralelizacije i vektorizacije, posebno u P2G fazi.

## Napomene

- Procesor raspolaže sa 16 logičkih niti, dok je u ovom eksperimentu testirano najviše 12. Performanse pri korištenju svih 16 niti nisu obuhvaćene ovim mjerenjem. Za njihovu analizu potrebno je ponoviti eksperiment uz dodatnu konfiguraciju `--threads 1 2 4 6 8 10 12 16`.
- Mjerenja su izvršena na drugom računaru i uz drugi kompajler u odnosu na ranije rezultate (Ryzen 5 5600X, GCC 16.2.0), zbog čega se apsolutna vremena izvršavanja ne mogu direktno porediti. Poređenje je smisleno prvenstveno kroz omjere ubrzanja unutar iste serije mjerenja.
- U ranijim mjerenjima zabilježene su određene razlike u ponašanju G2P faze. Jedno od mogućih objašnjenja je razlika u postavkama automatske vektorizacije, ali se taj uticaj ne može izdvojiti kao jedini uzrok jer su se promijenili i računar i kompajler.

Izvještaj se odnosi na rezultate izmjerene na commitu `f9642b4`.