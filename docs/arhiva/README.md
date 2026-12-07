# Arhiva ranijeg rada

Dokumenti ovdje opisuju postavke i zaključke iz ranijih faza. Aktuelne komande i završne tabele su u [indeksu projekta](../README.md).

| Izvor | Šta se može provjeriti |
|---|---|
| [Status Dana 1](dan-1-status.md) | Početni build, testovi, priprema uProf-a i referentnog benchmarka. |
| [Profiliranje i specifikacije](profiliranje-i-specifikacije.md) | Zapis testiranja uProf-a, podaci o računarima i početni profil R1. |
| [Uska grla Dana 2](Dan2_Uska_Grla.pdf) | Na navedenom Ryzen 5 5600X pritisak dominira u tri snimanja v0. Interpolacije su drugi veliki trošak, a Jacobi na referentnom ulazu doseže limit prije konvergencije. |
| [Rezultati optimizacija](optimizacijaRez.pdf) | Pojedinačne varijante solvera i transfera i dodatne sekvencijalne optimizacije. Pokušaj s red-black Gauss–Seidelom mijenja kontrolne brojeve, a Jacobi s većim limitom mijenja tačnost projekcije. |
| [Historijska evaluacija](historijska-evaluacija.md) | Početna mjerenja R1, eksperimenti Dana 3, ponovno profiliranje v1 i ranije OpenMP probe. |
| [Dan 5](dan-5.md) | Validacija taga v2 i ranije mjerenje četiri režima na R2 za `5e29db4`. |
| [Analiza memorije](performance_analysis.md) | Procjene zauzeća osnovnih polja i raniji postupak mjerenja po fazama. |

[Zbirni historijski CSV-ovi](../../benchmarks/arhiva/) sačuvani su u izvornom obliku. Za dio redova nedostaju računar, build postavke ili pouzdan commit. Ta mjerenja ostaju uz kontekst u kojem su opisana. Za `optimizacijaRez.pdf` zadržane su postavke i oznake iz izvještaja, bez dodatnog pripisivanja rezultata računaru.
