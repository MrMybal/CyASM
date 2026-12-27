---
id: analysis
title: Créer un modèle à partir de prises
description: Choisir les prises, découper des notes successives et corriger une erreur d’octave ou de timbre.
section: Python
order: 3
sourceRevision: 1
---

## Choisir les prises {#takes}

Enregistrez une seule note bien définie à la fois. Conservez l’attaque et le relâchement. Commencez par une note tous les trois ou quatre demi-tons et réservez une prise intermédiaire pour la comparaison. Cet exemple utilise trois WAV distincts.

```powershell
.venv\Scripts\python -m cyasm analyse a3.wav c4.wav e4.wav --name Reed --out trio.cyasm --split off
.venv\Scripts\python -m cyasm evaluate trio.cyasm a3.wav c4.wav e4.wav
```

Gardez les prises dans le même ordre pour `evaluate`. Examinez le tableau `zones` avant d’ajouter des prises. Si une note est reconnue une octave trop bas, indiquez sa hauteur à l’analyse.

## Découper une prise longue {#split}

- `--split auto` cherche des notes distinctes dans les prises de plus de quatre secondes et découpe dès qu’il en détecte au moins deux.
- `--split on` examine aussi les prises courtes. La sélection peut retenir jusqu’à trois nuances par hauteur. Consultez `notesFound` et le nombre de zones dans `splits`.
- `--split off` conserve une zone par fichier. Utilisez-le si une longue résonance est prise pour une nouvelle note.

`--note 69` donne une indication de hauteur MIDI et `--velocity 0.8` fixe la vélocité. Chaque valeur s’applique à toutes les prises de la commande. Réservez une hauteur fixe aux fichiers d’une même note.

## Choisir le type de son {#options}

| Option | Quand l’essayer |
| --- | --- |
| `--partials inharmonic` | Les modes d’une cloche ou d’une lame s’écartent des multiples entiers de la fondamentale. |
| `--partials harmonic` | Une note tenue avec vibrato a été classée comme inharmonique. |
| `--kind string` | Essayez une corde physique pour une note pincée. Vérifiez la valeur renvoyée dans `kind`. |
| `--kind partials` | Conservez les partiels pour comparer leur rendu à celui de la corde. |
| `--loop on` ou `--loop off` | Écoutez une longue tenue ou conservez une extinction naturelle. |
| `--no-attack` | Comparez le début sans la composante d’attaque séparée. |
| `--jobs 1` | Limitez les analyses simultanées si les longues prises occupent trop de mémoire. |

## Paquets facultatifs {#extras}

Le lecteur WAV accepte les fichiers PCM à 8, 16, 24 ou 32 bits et les flottants à 32 ou 64 bits. Pour le FLAC ou l’AIFF, installez l’option `audio` avec `.venv\Scripts\python -m pip install -e "python[audio]"`.

L’option `refine` demande PyTorch, dont le téléchargement peut être volumineux. Utilisez `--refine --device cpu` pour affiner les partiels. L’affinage traite une note à la fois et ignore les cordes physiques. [Comparez le résultat](doc:compare#scores) avant de remplacer le modèle précédent.
