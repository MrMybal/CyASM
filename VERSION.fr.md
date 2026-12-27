# CyASM 0.1.0

[English](VERSION.md) · [README](README.fr.md) · [Suivi des problèmes](https://github.com/MrMybal/CyASM/issues)

**En développement · Windows x64 · Format de fichier 1**

## Contenu de cette version

- Analyser des prises séparées ou des notes successives, choisir des partiels harmoniques
  ou inharmoniques, modéliser les cordes pincées et conserver la stéréo.
- Produire un WAV et comparer le modèle à une prise en Python. Convertir les modèles
  `.cysound` de CyDaw sans installer CyDaw.
- Lire et écrire le même [format binaire](docs/Format.fr.md) en Python et en C++.
  L’interface C++ reçoit des tampons en mémoire et laisse la destination intacte en cas d’échec.
- Jouer plusieurs notes avec des événements à l’échantillon près, une hauteur par note,
  une pédale de maintien et des réglages en direct. Changer de modèle pour les prochaines
  notes ou actualiser les notes tenues compatibles.

## Prérequis et limites

Les outils d’analyse demandent Python 3.10 ou plus récent et NumPy 1.26 ou plus récent.
La bibliothèque C++ demande CyDSP 0.7.x. Les anciennes versions comme 0.4.7 ne fournissent
pas `SoundModel.h`. La plateforme testée est Windows x64. Linux, macOS et ARM64 restent à vérifier.

- Les grands changements de niveau des harmoniques, du bruit ou de l’attaque peuvent produire des paliers audibles.
- Les cloches, les lames et les notes très aiguës peuvent demander davantage de prises.
  Les vibratos des prises voisines peuvent se superposer entre deux hauteurs.
- Les [mesures](docs/Mesures.fr.md) comparent les niveaux et les spectres.
  Elles ne comprennent ni séance d’écoute ni mesure de l’affinage sur carte graphique.

Consultez [le développement et la provenance](docs/Etapes.fr.md) pour le périmètre des tests
et [les demandes à CyDSP](CyDSPForCyASM.fr.md) pour les améliorations de lecture en attente.
