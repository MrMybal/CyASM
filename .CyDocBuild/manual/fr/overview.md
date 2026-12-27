---
id: overview
title: De l’enregistrement à l’instrument
description: Choisir un point de départ pour créer, écouter ou jouer un modèle sonore.
section: Premiers pas
order: 1
sourceRevision: 1
---

CyASM permet d’enregistrer quelques hauteurs et de jouer les notes intermédiaires. L’outil Python suit l’évolution des partiels, du bruit et de l’attaque de chaque note. La bibliothèque C++20 joue ensuite le modèle `.cyasm` dans une application audio.

```diagram
WAV -> Python · analyse -> .cyasm -> C++ · Instrument
```

## Par où commencer ? {#start}

| Ce que vous avez | Première étape |
| --- | --- |
| Le code source seul | [Fabriquer une note et la transposer](doc:first-note#recording) |
| Un ou plusieurs enregistrements | [Choisir les prises et créer un modèle](doc:analysis#takes) |
| Un fichier `.cysound` de CyDaw | [Convertir un modèle](doc:compare#convert) |
| Un fichier `.cyasm` | [Écouter un WAV](doc:compare#render) ou [intégrer le traitement audio](doc:playback#load) |

## Que se passe-t-il quand on joue ? {#zones}

Une **zone** décrit une hauteur et une vélocité enregistrées. Pour jouer une note intermédiaire, le lecteur combine les informations des zones voisines. Il peut changer la hauteur indépendamment de la vitesse de lecture de l’enveloppe. Le son conserve aussi le vibrato de l’enregistrement.

Commencez par quelques notes espacées. Écoutez à mi-chemin entre elles et ajoutez une prise là où le timbre change brusquement. Pour une cloche ou une lame accordée, il faudra parfois enregistrer chaque note.

Le logiciel est sous licence MIT. Gardez une trace des droits sur les enregistrements lorsque vous [enregistrez ou partagez un modèle](doc:files#metadata).
