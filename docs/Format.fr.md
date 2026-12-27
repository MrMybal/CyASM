# Le format `.cyasm`, version 1

Un fichier contient un modèle : son nom, son origine, la licence du son et ses zones, une par note
enregistrée. Les champs d'une zone sont ceux de `cydsp::SoundModelZone` ; leur sens est décrit dans
`cydsp/synthesis/SoundModel.h`.

- C++ : `src/ModelFile.cpp`. Python : `python/cyasm/model_file.py`. Pour un même modèle, les deux
  écrivent les mêmes octets.
- Tous les nombres sont en petit-boutiste. `u8`, `u32`, `u64` : entiers sans signe ; `i32` : entier
  signé ; `f32` : flottant IEEE de 32 bits. Rien n'est aligné.
- Changer ce format change son numéro de version, ce document, le C++ et le Python.

## En-tête, 24 octets

| Position | Type | Contenu |
|---|---|---|
| 0 | 8 octets | Signature : `89 43 79 41 53 4D 0D 0A` (`\x89CyASM\r\n`) |
| 8 | u32 | Version : 1 |
| 12 | u64 | Taille du fichier, en-tête compris |
| 20 | u32 | CRC-32 (celui de zlib) des octets 0 à 19, puis de 24 à la fin |

La signature repère un fichier passé par un transfert en mode texte. La version se lit avant tout le
reste : un lecteur refuse une version qu'il ne connaît pas, sans essayer de la comprendre.

## Contenu

| Type | Contenu |
|---|---|
| texte | Nom |
| texte | Origine : enregistrements, auteur, adresse |
| texte | Licence du son. Vide : inconnue |
| u32 | Nombre de zones, 1 au moins |
| zones | L'une après l'autre |

Un **texte** est un `u32`, son nombre d'octets, puis ces octets en UTF-8.
Une **liste** est un `u32`, son nombre de valeurs, puis ces valeurs en `f32`.
Une **liste de trames** est un `u32`, son nombre de valeurs, puis ces valeurs en nombres serrés, sur une
colonne.

## Une zone

Dans cet ordre :

| Type | Contenu |
|---|---|
| i32 | Note enregistrée, en MIDI |
| 6 × f32 | f0 (Hz), vélocité, gain, durée d'une trame (s), inharmonicité, attaque (s) |
| i32 | Nombre de trames |
| 3 × i32 | Début et fin de la boucle, début du relâchement ; −1 : aucun |
| 2 × i32 | Nombre de partiels K, nombre de bandes de bruit B |
| liste de trames | Trames gardées. Vide : toutes. Leur nombre est celui des lignes, R |
| liste | Rapports libres des partiels. Vide : harmoniques |
| liste | Bords des bandes (Hz), B + 1 |
| table R × K, amplitudes | Partiels |
| table R × B, puissances | Bruit |
| u32 | Nombre de valeurs de hauteur : 0 ou R |
| table × 1, centièmes | Hauteur, en cents |
| liste de trames | Lignes de stéréo, S lignes |
| u8 | 1 si les partiels ont deux côtés. Alors : côtés S × K (amplitudes), K cosinus et K sinus de la phase du côté droit, en f32 |
| u8 | 1 si le bruit a deux côtés. Alors : côtés S × B (puissances), B cohérences, en f32 |
| u32 | Longueur de la tête. Si elle n'est pas nulle : u8 canaux (1 ou 2), f32 fréquence, i32 fondu, liste des phases, son |
| u32 | Longueur de l'attaque. Si elle n'est pas nulle : f32 fréquence, f32 gain, son sur un canal |
| u32 | Nombre d'harmoniques de la corde. S'il n'est pas nul : la corde |

La **corde** : 4 × f32 (gain, pôle, zéro, dispersion), 3 × i32 (ordre, étages, trame de départ), un
`u32` et autant de creux de 3 × f32 (Hz, q, dB), la table de l'excitation (dixièmes, une colonne), la
liste des bords du corps, un `u32` et la table du corps (dixièmes, une colonne).

## Tables, côtés et sons

Chacun commence par un `u8`, son unité. L'unité 0 veut dire « en clair » : des `f32`, ligne par ligne
(pour des côtés : tous les gauches puis tous les droits ; pour un son : un canal puis l'autre). Sinon,
des nombres serrés n, qui valent :

| Unité | Valeur | Limites de n |
|---|---|---|
| 1, amplitude | 10^(n / 200) ; −1200 vaut 0 | −1200 à 1200 |
| 2, puissance | 10^(n / 100) ; −2000 vaut 0 | −2000 à 600 |
| 3, centième | n / 100 | ± 2^24 |
| 4, dixième | n / 10 | ± 2^24 |
| 5, côtés | Droite sur gauche, en dixièmes de décibel | ± 1200 |
| 6, son | n × facteur, le facteur étant un `f32` écrit avant les nombres | ± 2^24 |

Les calculs se font sur 64 bits, puis s'arrondissent à 32. Celui d'un son se fait sur 32 bits.
Côtés d'amplitudes, avec r = 10^(n / 200) : gauche = √(2 / (1 + r²)), droite = gauche × r. Côtés de
puissances, avec q = 10^(n / 100) : gauche = 2 / (1 + q), droite = gauche × q.

L'écrivain ne prend une unité serrée que si elle redonne chaque valeur au bit près ; sinon il écrit
en clair. **Un fichier ne perd donc jamais rien**, sauf si l'arrondi est demandé
(`ModelWriteOptions::rounded`, `rounded=True`). L'analyse et la conversion donnent des valeurs déjà
rondes, donc de petits fichiers.

## Nombres serrés

Des entiers signés de 32 bits, en R lignes et C colonnes. Une table sans case n'écrit rien. Sinon :

1. **u8, l'ordre**, de 0 à 3. L'ordre 1 remplace chaque ligne, sauf la première, par sa différence avec
   la précédente (modulo 2^32). L'ordre 2 recommence sur le résultat ; l'ordre 3 aussi. L'écrivain garde
   l'ordre qui donne le moins de bits, le plus petit à égalité.
2. Chaque nombre devient sans signe : 0, −1, 1, −2… s'écrivent 0, 1, 2, 3…
3. **Les largeurs** : pour chaque bloc de 8 lignes, pour chaque colonne, 5 bits : le nombre de bits du
   plus grand nombre de ces 8 lignes. 31 veut dire 32.
4. **Les nombres** : pour chaque bloc, chaque colonne, chaque ligne, sur la largeur dite.

Les bits se rangent du plus faible au plus fort. Les largeurs, puis les nombres, se complètent chacun à
l'octet.

## Ce que le lecteur refuse

`readModel` ne modifie rien quand il refuse. Il vérifie la signature, la version, la taille, puis le
CRC, avant de lire le contenu. Un contenu au CRC juste est vérifié aussi : aucune longueur n'est crue
avant que ses octets soient là, et `SoundModel::create` valide chaque valeur.

| `Status` | Raison |
|---|---|
| `unsupported_format` | La signature n'est pas la bonne |
| `incompatible_version` | Une autre version |
| `end_of_stream` | Fichier coupé |
| `io_error` | Fichier abîmé, ou plus long que prévu |
| `invalid_argument` | Un contenu qui ne peut pas être joué |
| `allocation_failed` | Pas assez de mémoire |

## Taille

Les 80 modèles d'usine de CyDaw (4 125 zones) passent de 210,2 Mo en `.cysound` à 109,1 Mo, sans qu'une
valeur change. Mesuré sur 14 d'entre eux, le début des enregistrements (la tête) fait un peu moins de la
moitié d'un fichier, les partiels un tiers, le bruit un cinquième.
