# Literatura i referentne implementacije

## Naučni radovi

| Rad | Tema relevantna za projekat |
|---|---|
| [Harlow i Welch, 1965](harlow-welch-1965.pdf) | Marker-and-cell pristup i raspored brzina na mreži za nestišljivi fluid. |
| [Brackbill i Ruppel, 1986](brackbill-ruppel-1986.pdf) | Izvorna FLIP metoda i razmjena veličina između čestica i mreže. |
| [Brackbill, Kothe i Ruppel, 1988](brackbill-kothe-ruppel-1988.pdf) | FLIP kao particle-in-cell metoda s malom numeričkom disipacijom. |
| [Zhu i Bridson, 2005](zhu-bridson-2005.pdf) | PIC/FLIP transfer i miješanje pri simulacijama zasnovanim na česticama. |
| [Zou i Lou, 2026](zou-lou-2026.pdf) | Dodatni kontekst za ubrzavanje simulacije fluida na GPU-u. |
| [Williams, Waterman i Patterson, 2009](roofline-2009.pdf) | Roofline model povezuje računarski rad, memorijsku propusnost i performanse. |
| [Schryen, 2024](schryen-2024.pdf) | Metodološki kontekst za ubrzanje, efikasnost i skaliranje paralelnog izvršavanja. |

## Primjeri koda i tutorijali

- [fluid-engine-dev](https://github.com/doyubkim/fluid-engine-dev) — C++ simulacijski okvir s PIC, FLIP i APIC implementacijama.
- [Blender FLIP Fluids](https://github.com/rlguy/Blender-FLIP-Fluids) — primjer veće 3D FLIP implementacije i vizualizacije.
- [Mantaflow](https://github.com/thunil/mantaflow) — istraživački okvir za simulaciju fluida s C++ jezgrom.
- [2d-fluid-sim](https://github.com/davrempe/2d-fluid-sim) — dvodimenzionalni PIC/FLIP primjer, MAC mreža i pritisna projekcija.
- [Ten Minute Physics, tutorijal 18](https://matthias-research.github.io/pages/tenMinutePhysics/index.html) — praktični pregled FLIP simulacije.
- [pbs-sandfluid](https://github.com/boelukas/pbs-sandfluid) — PIC i FLIP implementacije u Taichiju.

Primjena u projektu opisana je u [pregledu verzija i optimizacija](../verzije.md).
