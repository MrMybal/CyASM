# Demandes à CyDSP

Ce qui manque à CyDSP 0.7 pour CyASM : le besoin, la raison, la vérification attendue. Aucune n'est
bloquante. Rien n'a été modifié dans CyDSP.

## 1. `harmonics`, `noise` et `attack` sans paliers

**Besoin.** Dans `SoundModelVoice`, faire glisser ces trois niveaux sur les 32 échantillons d'un pas de
contrôle, comme les amplitudes des partiels.

**Raison.** Ils s'appliquent d'un coup, au début du pas. Un changement pendant une note fait un saut.
`cyasm::Instrument` l'adoucit : il répartit le changement sur 50 ms, soit 75 sauts. Il en reste, pour le
plus grand changement possible (de 0 à 2), une rudesse à 28 dB sous celle d'une note coupée net. Les autres
réglages, qui passent par les amplitudes, sont entre 59 et 80 dB en dessous.

**Vérification attendue.** Une note tenue sans partiel au-dessus de 1,5 kHz, `harmonics` de 2 à 0 pendant
qu'elle sonne : la quatrième différence du signal reste à 50 dB au moins sous celle d'une note coupée
(mesure `clickAt` de `tests/InstrumentTests.cpp`). De même pour `attack` pendant la tête.

## 2. Une fin de modèle sans saut

**Besoin.** À la dernière trame d'une zone, descendre au silence sur un pas de contrôle au moins, au lieu
de s'arrêter.

**Raison.** Une note finit net à sa dernière trame, quel que soit son niveau. Parmi les 80 modèles
d'usine de CyDaw, 323 zones sur 4 125, dans 12 modèles, finissent à moins de 20 dB sous leur maximum :
tout le modèle Caveman Cosmonaut, par exemple. L'analyse de CyASM ajoute maintenant une dernière trame silencieuse, mais les modèles déjà faits, et ceux d'un autre
outil, gardent le défaut. La conversion n'y touche pas : elle ne change aucune valeur.

**Vérification attendue.** Un modèle dont toutes les trames ont le même niveau, sans boucle, joué jusqu'à
sa fin : pas de saut plus fort que la pente d'un fondu de 32 échantillons.

## 3. `setPitchRatio` sur une corde

**Besoin.** Que la hauteur d'une corde pincée (`SoundModelString`) suive `setPitchRatio` pendant qu'elle
sonne.

**Raison.** La corde s'accorde à son départ. Un `pitch` envoyé ensuite déplace les partiels d'une note
ordinaire, mais pas une corde : une molette ou un glissé reste sans effet sur une guitare.

**Vérification attendue.** Une corde à 220 Hz, `setPitchRatio(2^(2/12))` après 0,2 s : 0,1 s plus tard, la
fréquence mesurée est à moins de 2 cents de 246,9 Hz, sans saut audible, sans allocation, et le son reste le
même pour toutes les tailles de blocs.

## 4. `brightness` selon la fréquence, pour les rapports libres

**Besoin.** Quand une zone a des `ratios`, calculer la pente de `brightness` et de `velocityBrightness` avec
le rapport du partiel, pas avec son numéro.

**Raison.** La pente est de `log2(k)` décibels par unité pour le partiel numéro k. C'est juste pour des
harmoniques. Une cloche a souvent dix partiels sous le double de sa note : le dixième reçoit la pente d'un
son trois octaves plus haut. `velocityBrightness` vaut 3 par défaut : toute note jouée à une autre vélocité que
celle de l'enregistrement est touchée.

**Vérification attendue.** Une zone de deux partiels aux rapports 1 et 2, et la même avec cinq partiels
muets intercalés entre les deux : même son, au bit près, pour `brightness` = 6.
