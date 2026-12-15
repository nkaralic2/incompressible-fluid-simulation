## 1. Cilj

Cilj eksperimenta je ispitati kako veličina računske mreže utiče na vrijeme izvršavanja jednog koraka simulacije i na ubrzanje koje donose OpenMP paralelizacija i SIMD vektorizacija. Broj niti u paralelnim režimima je fiksiran (4), a mijenja se veličina mreže: 64×64, 128×128 i 256×256.

## 2. Metodologija

### Režimi izvršavanja

| Režim | Niti | Vektorizacija |
|---|---|---|
| `sequential` | 1 | isključena |
| `simd` | 1 | SIMD direktive i automatska vektorizacija |
| `openmp` | 4 | isključena |
| `openmp-simd` | 4 | OpenMP uz SIMD direktive i automatsku vektorizaciju |

Režimi `sequential` i `simd` nemaju OpenMP runtime, pa su jednonitni. `sequential` je referenca za izračun ubrzanja, zato je jednonitna referenca nužna. Broj niti je fiksiran na 4 u oba paralelna režima (`openmp` i `openmp-simd`).

### Ulaz i postavke

- Seed 42, 200 koraka, vremenski korak 1/60 s, najviše 100 Jacobi iteracija.
- Broj čestica: 3 225 (64×64), 13 137 (128×128) i 53 504 (256×256).
- Mjeri se samo petlja simulacije, bez inicijalizacije, renderovanja i pisanja kadrova.

### Mjerenje

Za svaku konfiguraciju provedene su tri serije od po pet ponavljanja, uz promjenu redoslijeda konfiguracija između serija. Prikazani su medijani serija (`summary.csv`). Ubrzanje je `T_sekv / T_režim` na istoj mreži. Vrijeme po fazama mjeri se u zasebnom prolazu (`faze.csv`), da očitavanje sata ne utiče na ukupna vremena.

### Okruženje

Računar R3 (AMD Ryzen 7 5800H, Windows 11), g++ 14.2.0 (MinGW-Builds), `RelWithDebInfo`, commit `42b858c2` (build s lokalnim izmjenama). 
Postavka napajanja: Balanced (Windows Power mode), laptop na punjaču.

### Ponavljanje mjerenja

Mjerenja su dobijena skriptom `scripts/benchmark-modes.py`, pokrenutom iz korijena Git repozitorija:

```powershell
py -3 scripts\benchmark-modes.py --machine R3 --cpu "AMD Ryzen 7 5800H with Radeon Graphics" --sizes 64 128 256 --threads 4 --fixed-grid 128 --series 3 --repeats 5 --output output\bench-R3-velicine
```

Potrebni su CMake, Ninja, C++17 kompajler (ovdje g++ 14.2.0), Python 3 i matplotlib (za graf). Skripta gradi četiri režima (`sequential`, `simd`, `openmp`, `openmp-simd`), svaki u zasebnom direktoriju, pokreće testove i mjeri tri veličine mreže. Opcije: `--threads 4` fiksira broj niti u OpenMP režimima, `--series 3` je broj serija, a `--repeats 5` broj ponavljanja po seriji. Za OpenMP režime se postavlja `OMP_DYNAMIC=FALSE`.

Rezultati se spremaju u direktorij zadan opcijom `--output`:

- `summary.csv`: medijani tri serije, ubrzanje i raspon (tabela i graf u odjeljku 3)
- `reference-all.csv`: jedan red po seriji, s rasponom ponavljanja
- `ponavljanja.csv`: vremena svakog pojedinačnog ponavljanja
- `faze.csv`: vrijeme i ubrzanje po fazama
- `grid-scaling.png`: graf zavisnosti od veličine mreže (Slika 1)


## 3. Rezultati

Medijan vremena (ms/korak) i ubrzanje prema sekvencijalnom režimu:

| Mreža | sequential | simd (1 nit) | openmp (4 niti) | openmp-simd (4 niti) |
|---|---|---|---|---|
| 64×64 | 0.752 (1.00x) | 0.798 (0.94x) | 0.743 (1.01x) | 0.778 (0.97x) |
| 128×128 | 2.873 (1.00x) | 2.967 (0.97x) | 1.996 (1.44x) | 2.147 (1.34x) |
| 256×256 | 13.171 (1.00x) | 13.418 (0.98x) | 7.538 (1.75x) | 7.194 (1.83x) |

![alt text](grid-scaling.png)
*Slika 1: Vrijeme izvršavanja po koraku i ubrzanje u odnosu na sekvencijalni režim u zavisnosti od veličine mreže.*

Raspon medijana tri serije (min–max, ms/korak) za ključne slučajeve:

| Mreža | Režim | Raspon |
|---|---|---|
| 64×64 | sequential | 0.699–0.763 |
| 64×64 | openmp | 0.680–0.784 |
| 64×64 | openmp-simd | 0.775–0.862 |
| 128×128 | openmp | 1.980–2.008 |
| 128×128 | openmp-simd | 2.123–2.158 |
| 256×256 | sequential | 12.839–14.276 |
| 256×256 | openmp | 6.595–7.637 |
| 256×256 | openmp-simd | 7.108–8.037 |

Vrijeme po fazama na 256×256 (ms/korak, ubrzanje prema istoj fazi u `sequential` režimu):

| Faza | sequential | openmp | openmp-simd | simd |
|---|---|---|---|---|
| P2G | 2.371 | 2.364 (1.00x) | 2.396 (0.99x) | 2.388 (0.99x) |
| Gravitacija | 0.120 | 0.122 (0.99x) | 0.121 (0.99x) | 0.121 (0.99x) |
| Pritisak | 1.334 | 1.305 (1.02x) | 1.844 (0.72x) | 1.750 (0.76x) |
| G2P | 1.288 | 0.643 (2.00x) | 0.501 (2.57x) | 0.931 (1.38x) |
| Advekcija | 8.088 | 3.131 (2.58x) | 3.080 (2.63x) | 8.069 (1.00x) |

## 4. Analiza

### Rast vremena s veličinom mreže

Broj ćelija raste 16 puta (sa 4 096 na 65 536). Vrijeme sekvencijalnog režima raste oko 17.5 puta (0.752 → 13.171 ms), dakle približno linearno u broju ćelija, uz mali dodatni rast koji bi mogao potjecati od efekata keša. Kod `openmp` vrijeme raste oko 10 puta (0.743 → 7.538 ms), a kod `openmp-simd` oko 9 puta (0.778 → 7.194 ms). Paralelizacija se zato sve više isplati kako raste obim posla.

### Mala mreža (64×64)

Nema mjerljivog dobitka. Ubrzanja su 0.94x–1.01x, a rasponi serija (npr. 0.680–0.784 za `openmp`) pokrivaju razlike između režima. Mreža 64×64 ima 3 225 čestica, što je ispod praga od 4 096 čestica za paralelizaciju petlji nad česticama, pa se korak vjerovatno izvršava sekvencijalno. To se slaže s fazama: ni advekcija nije ubrzana (0.99x), dok je na 128×128 (13 137 čestica) ubrzana 2.37x. Vrijednost praga treba potvrditi u izvornom kodu.

### Skaliranje s veličinom mreže

`openmp` postiže 1.44x na 128×128 i 1.75x na 256×256, a `openmp-simd` 1.34x i 1.83x. Na 128×128 je `openmp` stabilno bolji od `openmp-simd` (rasponi serija se ne preklapaju). Na 256×256 se rasponi preklapaju (do 7.64 ms kod `openmp`, od 7.11 ms kod `openmp-simd`), pa se ne može tvrditi da je jedan režim bolji. Zbog velikog raspona serija ubrzanja na 256×256 treba shvatiti kao okvirna.

### Efikasnost i Amdahlov zakon

S 4 niti idealno ubrzanje je 4x, a postignuto je 1.75–1.83x, tj. efikasnost oko 44–46%. Fazna analiza pokazuje zašto. Na 256×256 advekcija čini oko 61% sekvencijalnog vremena i ubrzava se oko 2.6x, a G2P (oko 10%) 2.0x (`openmp`), odnosno 2.6x (`openmp-simd`). P2G, gravitacija i projekcija pritiska ostaju na oko 1.0x, a zajedno su oko 29% sekvencijalnog vremena (3.83 od 13.17 ms).Prema dokumentaciji simulatora, prag za mrežne petlje je 262 144 ćelije, a za Jacobi 65 536 aktivnih ćelija. Mreža 256×256 ima ukupno 65 536 ćelija, pa ne prelazi te pragove. To objašnjava zašto fazni podaci pokazuju paralelizam samo u fazama nad česticama (G2P i advekcija).

Kad bi se preostalih 71% savršeno ubrzalo 4x, ukupno ubrzanje bi bilo 13.17 / (3.83 + 9.38/4) ≈ 2.1x. Stvarnih 1.75–1.83x je ispod toga jer ni advekcija ni G2P ne dostižu 4x (mogući razlog je memorijska propusnost, što ovi podaci ne dokazuju). Vrijednosti 29% i 2.1x su računate iz faznih vremena, a nisu direktno izmjerene.

### SIMD bez paralelizma

Režim `simd` ne daje ubrzanje (0.94x, 0.97x, 0.98x). Fazni podaci pokazuju da se dobitak i gubitak poništavaju. G2P je s SIMD-om 1.35–1.38x brži, ali je faza pritiska sporija (0.60x, 0.69x i 0.76x na 64×64, 128×128 i 256×256). Zašto je pritisak sporiji ne može se zaključiti iz ovih brojki, to bi trebalo provjeriti u kodu `PressureSolver`. Razlike od nekoliko procenata su unutar raspona serija, pa je ispravan zaključak da SIMD ne donosi ubrzanje, a ne da je sporiji.

### `openmp` prema `openmp-simd`

Na 128×128 `openmp` pobjeđuje jer je pritisak u `openmp-simd` sporiji (0.618 prema 0.414 ms), a to ne nadoknađuje brži G2P (0.203 prema 0.238 ms). Na 256×256 zbir faznih vremena ide u korist `openmp` (7.57 prema 7.94 ms), dok ukupna mjerenja daju obrnuto (7.54 prema 7.19 ms). Ta dva izvora se ne moraju slagati jer se faze mjere u zasebnom prolazu, što potvrđuje da na 256×256 nema jasnog pobjednika.

## 5. Ograničenja

- Mjerenje je rađeno na jednom računaru (R3), s fiksnih 4 niti. Procesor ima više jezgri od 4, pa rezultati ne pokazuju skaliranje s brojem niti (to je predmet eksperimenta A).
- Build je imao lokalne izmjene u odnosu na commit `42b858c2` (`lokalne_izmjene = True`).
- Rasponi serija na 256×256 su veliki (npr. 12.84–14.28 ms za `sequential`), pa su ubrzanja okvirna.
- Uzroci (memorijska propusnost, pragovi za OpenMP, ponašanje SIMD-a u fazi pritiska) su hipoteze koje ova mjerenja ne potvrđuju.

## 6. Zaključak

Veličina mreže presudno utiče na isplativost paralelizacije. Na 64×64 nijedan režim ne donosi mjerljiv dobitak, na 128×128 `openmp` s 4 niti daje 1.44x, a na 256×256 ubrzanje doseže 1.75x (`openmp`) i 1.83x (`openmp-simd`), uz razliku između ta dva režima unutar šuma. Ubrzanje je ograničeno na oko 2.1x zbog faza P2G, gravitacije i pritiska, koje se ne ubrzavaju, a SIMD sam po sebi ne pomaže jer gubitak u fazi pritiska poništava dobitak u G2P. Za veće ubrzanje najviše se isplati paralelizovati P2G i fazu pritiska.
