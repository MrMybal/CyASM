# Mesures

Faites le 27 décembre 2026 sur un Ryzen 9 7900X (12 cœurs), Windows 10, Visual C++ 2022 en Release, à
48 kHz. D'autres programmes tournaient (processeur occupé entre 50 et 80 %) : les coûts sont donc plutôt
trop hauts.

## Qualité, sur quatorze instruments

Banques VSCO 2 CE et VCSL de Versilian Studios, sous licence CC0 1.0. Pour chaque instrument, une hauteur
enregistrée sur trois environ est **écartée**. Le modèle est fait avec les autres ; la bibliothèque C++ joue
ensuite les notes écartées, qui n'ont donc servi à rien dans le modèle. En comparaison : ce que ferait un
échantillonneur, l'enregistrement le plus proche transposé.

L'écart est la distance moyenne, en décibels, entre les niveaux par tiers d'octave, toutes les 20 ms, sur
5 secondes au plus, le niveau général égalisé. Le tableau donne la médiane des notes ; plus petit est mieux.

| Instrument | Zones | Notes écartées | Demi-tons jusqu'à la plus proche | Modèle | Échantillon transposé | Notes du modèle |
|---|---:|---:|---:|---:|---:|---:|
| Trompette | 14 | 6 | 3,0 | 5,4 | **5,0** | 1,8 |
| Cor | 18 | 9 | 3,0 | **4,7** | 8,2 | 1,2 |
| Clarinette | 24 | 9 | 4,0 | **6,5** | 9,9 | 2,1 |
| Flûte | 11 | 6 | 3,0 | **6,0** | 7,2 | 2,1 |
| Saxophone ténor | 32 | 14 | 2,0 | **5,2** | 5,4 | 1,6 |
| Violon, vibrato | 22 | 8 | 2,5 | **7,2** | 7,9 | 3,0 |
| Violoncelles (section) | 18 | 8 | 3,0 | **5,1** | 6,2 | 2,4 |
| Harpe | 28 | 14 | 3,0 | **6,5** | 7,0 | 2,1 |
| Clavecin | 19 | 9 | 2,0 | 6,9 | **6,4** | 2,3 |
| Piano | 58 | 26 | 2,0 | **5,4** | 5,6 | 3,5 |
| Marimba | 21 | 9 | 6,0 | 7,3 | **6,1** | 1,1 |
| Glockenspiel | 14 | 4 | 5,0 | 7,5 | **6,8** | 1,8 |
| Cloches tubulaires | 14 | 4 | 2,0 | 8,0 | **7,3** | 2,6 |
| Orgue | 15 | 6 | 3,0 | 6,9 | **5,7** | 2,4 |

« Notes du modèle » : les notes gardées, rejouées. Leur niveau est juste à 0,6 dB près (médiane de chaque
instrument). La médiane des 308 est de 2,1 dB.

Selon la distance jusqu'à la note gardée la plus proche :

| Distance | Notes | Modèle | Échantillon transposé | Modèle plus proche |
|---|---:|---:|---:|---:|
| 2 demi-tons | 59 | 6,0 | 5,9 | 30 |
| 3 demi-tons | 49 | 5,7 | 6,7 | 34 |
| 4 demi-tons | 13 | 6,5 | 9,0 | 10 |
| 5 demi-tons et plus | 11 | 7,3 | 7,7 | 5 |

**Ce qu'il faut en retenir.** Une note enregistrée est bien rendue. Entre deux notes, le modèle fait mieux que
l'échantillon transposé dans 79 cas sur 132. À 2 demi-tons, les deux se valent ; l'avantage du modèle est net à 3 et
4 demi-tons, avec une fraction de la taille. Une note tous les 3 ou 4 demi-tons est donc un bon espacement.

Une partie de l'écart ne vient pas de la méthode : d'une touche à l'autre, ces enregistrements changent de
niveau et de timbre. Le niveau d'une note écartée est faux de plus de 5 dB dans certains cas (flûte,
clarinette, harpe), pour le modèle comme pour l'échantillon.

## Là où la méthode échoue

- **Cloches, glockenspiel.** Entre deux notes, l'échantillon transposé reste plus proche. Chaque lame a ses propres
  partiels faibles ; le mélange de deux lames donne la moitié de chacune. Il faut enregistrer chaque note.
- **Orgue, clavecin, trompette.** Entre deux notes, l'échantillon est un peu plus proche aussi. Pour l'orgue, la
  cause est sans doute le mélange de plusieurs tuyaux par touche, qui battent autrement d'une touche à l'autre.
- **Extrême aigu** du piano, du violon et du glockenspiel : 4 à 7 dB d'écart, même pour les notes du modèle.
- **Vibrato.** Celui du violon est rejoué tel qu'il a été enregistré. Entre deux notes, deux vibratos différents
  se mélangent.
- **Ensembles.** Une section est rendue par des partiels uniques, dont l'amplitude bouge. Son timbre est bon (0,8 dB
  pour les notes du modèle), mais aucune mesure ne dit ici si l'effet de groupe s'entend encore.
- **Bruits irréguliers.** Le bruit est refait au hasard par bandes et par trames de 10 ms. Essai sur 24 sons de percussion,
  chacun rejoué par son propre modèle : gong, cymbale, timbale, triangle, grosse caisse, caisse claire et claquements
  sont à 1,8 à 4,3 dB. Un shaker frappé perd 1,8 dB de niveau, un roulement de caisse claire 1,2 dB , sans doute parce que leurs
  grains sont plus courts qu'une trame.
- **Corde physique**. Laissé libre (`--kind auto`), l'outil ne l'a gardée pour aucune note de harpe ni de clavecin :
  les partiels étaient plus proches.

## Taille et coût

Coût : temps de calcul médian d'un bloc de 512 échantillons, en pourcentage de la durée du bloc, sur un seul
cœur, avec 96 partiels en stéréo et le bruit. Le meilleur de trois essais.

| Instrument | Modèle | WAV des mêmes notes | Rapport | 1 voix | 16 voix |
|---|---:|---:|---:|---:|---:|
| Trompette | 0,67 Mo | 27,3 Mo | 40 | 1,5 % | 24,9 % |
| Cor | 0,71 Mo | 30,7 Mo | 43 | 1,2 % | 24,6 % |
| Clarinette | 1,32 Mo | 42,1 Mo | 32 | 1,6 % | 26,9 % |
| Flûte | 0,48 Mo | 28,4 Mo | 59 | 1,1 % | 24,2 % |
| Saxophone ténor | 1,53 Mo | 68,8 Mo | 45 | 2,0 % | 31,8 % |
| Violon, vibrato | 1,05 Mo | 54,1 Mo | 51 | 1,9 % | 31,1 % |
| Violoncelles (section) | 0,85 Mo | 48,7 Mo | 57 | 1,3 % | 24,3 % |
| Harpe | 0,82 Mo | 50,4 Mo | 61 | 1,2 % | 23,7 % |
| Clavecin | 0,74 Mo | 55,8 Mo | 75 | 1,1 % | 19,7 % |
| Piano | 2,57 Mo | 337,0 Mo | 131 | 1,4 % | 28,9 % |
| Marimba | 0,43 Mo | 22,9 Mo | 54 | 1,2 % | 22,3 % |
| Glockenspiel | 0,45 Mo | 13,0 Mo | 29 | 0,7 % | 15,7 % |
| Cloches tubulaires | 0,71 Mo | 51,2 Mo | 72 | 1,5 % | 30,8 % |
| Orgue | 1,04 Mo | 32,5 Mo | 31 | 1,6 % | 27,5 % |

- Les quatorze modèles : 13,4 Mo au lieu de 863 Mo, soit 65 fois moins.
- Avec 16 voix, 99 % des blocs restent sous 52 %, et le plus long est à 59 %. Seize notes qui partent sur le même
  échantillon prennent au plus 44 % du bloc.
- `setPartialLimit` allège peu : pour 16 voix de piano, 27,6 % avec 96 partiels, 23,3 % avec 48, 20,5 % avec
  24, 18,5 % avec 12. Les deux tiers du coût ne dépendent pas des partiels.
- Analyse : 13 minutes pour les 308 notes, 14 à la fois. Depuis, l'analyse a été
  accélérée, sans changer le résultat : une note de piano de 41 s prend 67 s, au lieu de 157.

## Le lecteur C++

- **Python et C++** : 22 notes jouées par les deux, le niveau diffère de 0,086 dB au plus.
- **Taille des blocs** : le son est identique au bit près, de 1 à 96 000 échantillons par bloc.
- **Clics.** Mesurés par rapport à une note coupée net. Départ, relâchement, vol de voix, pédale, réglages : −53 à −80 dB.
  Changer de modèle ou de nombre de partiels sous une note : −39 et −40 dB. Le plus grand saut possible de `harmonics` : −28 dB,
  d'`attack` : −32 dB ; voir la [demande 1](../CyDSPForCyASM.fr.md).

## Conversion des 80 modèles de CyDaw

4 125 zones, aucune valeur différente entre le C++ et Python, 210,2 Mo de `.cysound` devenus 109,1 Mo de `.cyasm`.

## Ce qui n'a pas été fait

- **Aucune écoute.** Tous ces écarts sont calculés ; les fichiers WAV attendent une oreille.
- `--refine` : testé sur une note fabriquée si PyTorch est installé, jamais sur ces instruments ni sur une carte graphique.
- Linux, macOS et ARM64 : ni compilés, ni testés. Le code compile et passe ses tests avec Visual C++ et avec clang, sous Windows.
- Une seule prise par note et par nuance : les autres prises des banques n'ont pas servi.

## Refaire ces mesures

Depuis la racine du projet, indiquez où se trouvent vos banques et vos modèles. Le premier
dossier doit contenir `vsco` et `vcsl`. Le second contient les `.cysound` à convertir.
Les chemins ci-dessous sont des exemples. Seul le dossier `out` reçoit les résultats.

```powershell
$banks = ".\data\banks"
$models = ".\data\models"
```

```powershell
.venv\Scripts\python tools\measure_instruments.py $banks out\instruments --tool build\validation\Release\cyasm_tool.exe
```

```powershell
.venv\Scripts\python tools\measure_instruments.py $banks out\instruments --tool build\validation\Release\cyasm_tool.exe --costs
```

```powershell
.venv\Scripts\python tools\check_cydaw_models.py $models out\factory --tool build\validation\Release\cyasm_tool.exe
```

`out\instruments` contient, par instrument, le modèle et trois fichiers WAV par note écartée : `-model`,
`-recording`, `-sampler`. `results.json` garde le détail de chaque note.
