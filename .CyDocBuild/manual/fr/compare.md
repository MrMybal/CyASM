---
id: compare
title: Écouter, mesurer et convertir
description: Comparer une zone à sa prise ou essayer une hauteur écartée du modèle.
section: Python
order: 4
parent: analysis
sourceRevision: 1
---

## Produire une note {#render}

La commande `render` écrit un WAV en virgule flottante à 48 kHz. Par défaut, le fichier dure deux secondes en stéréo. `--held` donne en secondes l’instant où la touche est relâchée. Prévoyez du temps après cet instant avec `--seconds`. Sélectionnez une zone par son indice à partir de zéro ou omettez `--zone` pour jouer l’instrument complet.

Avec le [modèle à trois notes](doc:analysis#takes), la première commande isole la deuxième zone. La seconde compare le modèle complet sur un ré, note MIDI 62, à une prise du même ré écartée de l’analyse.

```powershell
.venv\Scripts\python -m cyasm render trio.cyasm --zone 1 --mono --out zone.wav
.venv\Scripts\python -m cyasm evaluate trio.cyasm d4.wav --note 62 --velocity 0.8
```

## Lire la comparaison {#scores}

Sans `--note`, fournissez un fichier par zone dans l’ordre initial. Avec `--note`, chaque prise est comparée à cette hauteur. Choisissez une vélocité proche de la nuance enregistrée.

| Champ JSON | Interprétation |
| --- | --- |
| `levelDb` | Écart de niveau efficace. Une valeur positive indique un rendu plus fort. Visez zéro. |
| `bandErrorDb` | Écart moyen des niveaux par tiers d’octave audibles au fil du temps. Plus il est petit, plus le rendu est proche. |
| `spectralLoss` | Distance entre les spectres à plusieurs échelles de temps. Zéro indique une correspondance selon cette mesure. |
| `peakDb` | Niveau de crête du fichier produit. Gardez une marge avant de convertir en audio entier. |

Écoutez séparément l’attaque, la tenue et le relâchement. Un clic bref ou deux vibratos qui battent l’un contre l’autre peuvent s’entendre même si l’écart moyen est faible.

## Convertir des modèles CyDaw {#convert}

```powershell
.venv\Scripts\python -m cyasm convert bell.cysound --out bell.cyasm
.venv\Scripts\python -m cyasm convert a.cysound b.cysound --out converted
```

Pour une seule entrée, donnez directement le nom du fichier de sortie. Avec plusieurs entrées, `--out` désigne un dossier. Choisissez des noms de base distincts pour éviter d’écraser un résultat. La conversion lit les zones existantes sans réanalyser les prises. Renseignez [l’origine et la licence](doc:files#metadata) si vous les connaissez.
