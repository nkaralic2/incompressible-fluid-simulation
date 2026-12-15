Graf konstantnih n, različitih niti

Prvo pokretanje, prije optimizacijes

<img src="./slike/image3.png" style="width:6.5in;height:5.76389in" />

OPTIMIZOVANA SIMULACIJA

Na mreži 128×128, koja sadrži 13.137 čestica, vrijeme izvršavanja se smanjivalo s povećanjem broja niti. Sekvencijalni režim završio je korak za 1,157 ms, dok su OpenMP i OpenMP-SIMD s osam niti postigli 0,655 ms, odnosno 0,588 ms po koraku. To znači da je OpenMP-SIMD bio najbrži i ostvario približno 2,04 puta bolje vrijeme nego isti režim s jednom niti. Rezultati pokazuju da paralelno izvršavanje najviše koristi pri većem broju niti, dok je na jednoj niti bilo neznatno sporije od sekvencijalnog režima.

<img src="./slike/image6.png" style="width:6.5in;height:5.76389in" />

Graf konstantnih niti, različitih n

Prije optimizacije

<img src="./slike/image2.png" style="width:6.5in;height:5.18056in" />

OPTIMIZOVANA SIMULACIJA

Nakon izmjena openmp režim na mreži 256×256 prvi put prelazi ubrzanje od 2x (1.75x → 2.03x), a vrijeme koraka pada sa 7.54 na 6.81 ms, oko 10% brže. Napredak je vidljiv i na 128×128, gdje ubrzanje raste sa 1.44x na 1.54x. Efikasnost sa 4 niti na najvećoj mreži raste sa oko 44% na oko 51%. openmp-simd ostaje stabilan (1.83x → 1.90x) i na 256×256 zadržava ubrzanje od oko 1.9x. Imamo istu situaciju kao i ranije, tj. što je mreža veća, paralelizacija se više isplati. Mala mreža 64×64 i dalje ne daje dobitak, što se slaže s pragovima za paralelizaciju.

<img src="./slike/image5.png" style="width:6.5in;height:5.18056in" />

**Poređenje OpenMP strategija raspoređivanja**

Prije optimizacije

<img src="./slike/image4.png" style="width:6.5in;height:3.68056in" />

OPTIMIZOVANA SIMULACIJA

<img src="./slike/image1.png" style="width:6.5in;height:3.40278in" />

Na mreži 128×128, pri fiksnom broju od četiri niti, ispitivan je utjecaj različitih OpenMP strategija raspoređivanja i veličine bloka na vrijeme izvršavanja. Prije optimizacije najbolje rezultate ostvarila je strategija Dynamic s veličinom bloka 64, uz vrijeme od približno 2,29 ms po koraku. Nakon optimizacije najbrža je bila strategija Static s istom veličinom bloka, uz vrijeme od 1,49 ms po koraku. Time je zabilježeno smanjenje vremena izvršavanja od približno 34,9%, odnosno ubrzanje od 1,54 puta. Rezultati pokazuju poboljšanje performansi kod svih pet strategija raspoređivanja, dok Dynamic s malim veličinama bloka i dalje ostvaruje najlošije rezultate zbog potencijalno većeg troška raspoređivanja iteracija.

**Tabela: Poređenje vremena izvršavanja OpenMP strategija raspoređivanja prije i poslije optimizacije**

| Strategija       | Prije   | Poslije | Smanjenje vremena |
|------------------|---------|---------|-------------------|
| Static bez bloka | 2,64 ms | 1,67 ms | 36,7%             |
| Static s blokom  | 2,66 ms | 1,49 ms | 44,0%             |
| Dynamic s blokom | 2,29 ms | 1,55 ms | 32,3%             |
| Guided s blokom  | 2,30 ms | 1,56 ms | 32,2%             |
| Auto             | 2,53 ms | 1,67 ms | 34,0%             |