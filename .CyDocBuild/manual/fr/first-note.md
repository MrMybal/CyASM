---
id: first-note
title: Créer un premier modèle
description: Produire un la à 440 Hz, le transposer de trois demi-tons et comparer deux lecteurs.
section: Premiers pas
order: 2
parent: overview
sourceRevision: 1
---

Ouvrez PowerShell à la racine des sources de CyASM. Vérifiez que les noms des fichiers d’exemple sont libres ou choisissez d’autres noms. Vous pouvez remplacer `reed.wav` par votre propre enregistrement d’un la isolé à 440 Hz.

## Préparer Python {#python}

Utilisez Python 3.10 ou plus récent. L’installation dans cet environnement inclut NumPy. La dernière commande affiche `analyse`, `render`, `evaluate` et `convert`.

```powershell
python -m venv .venv
.venv\Scripts\python -m pip install -e python
.venv\Scripts\python -m cyasm --help
```

## Produire l’enregistrement {#recording}

Sans enregistrement, commencez par [compiler l’exemple](doc:integration#build). Ses 24 partiels et un peu de souffle produisent une note stéréo de 1,6 seconde. Sautez la première commande si vous utilisez votre propre WAV.

```powershell
build\validation\Release\cyasm_play_note.exe reed.wav
.venv\Scripts\python -m cyasm analyse reed.wav --note 69 --name Reed --out reed.cyasm
```

La dernière ligne JSON doit contenir `"done": true` et une entrée dans `zones`. Vérifiez que `note` vaut 69 et que `f0` est proche de 440 Hz. Le modèle se trouve dans `reed.cyasm`.

## Transposer et écouter {#listen}

```powershell
.venv\Scripts\python -m cyasm render reed.cyasm --note 72 --held 1 --seconds 2 --out c5.wav
.venv\Scripts\python -m cyasm evaluate reed.cyasm reed.wav
```

Ouvrez `c5.wav`. Vous devriez entendre une note plus aiguë, relâchée après une seconde, dans un fichier de deux secondes. La seconde commande [compare le modèle à la hauteur d’origine](doc:compare#scores) avec l’enregistrement initial. Le WAV transposé reste en dehors de cette comparaison.

## Vérifier le lecteur C++ {#native}

Une fois les outils compilés, ouvrez le même modèle et produisez un second WAV.

```powershell
build\validation\Release\cyasm_tool.exe check reed.cyasm
build\validation\Release\cyasm_tool.exe render reed.cyasm live.wav note=72 held=1 seconds=2
```

Vérifiez que l’outil indique une zone. Écoutez `live.wav` et `c5.wav` à volume modéré. Les deux doivent jouer la note MIDI 72. Le bruit et le niveau peuvent différer d’un lecteur à l’autre.
