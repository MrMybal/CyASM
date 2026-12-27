---
id: controls
title: Régler les voix et remplacer le modèle
description: Répartir le travail entre les fils et choisir les notes qui adoptent un son modifié.
section: C++
order: 7
parent: integration
sourceRevision: 1
---

## Modifier le son {#settings}

Sur le fil audio, copiez les derniers réglages et modifiez les champs utiles. Cet exemple relève la pente du spectre de 2 dB par octave par rapport au réglage neutre et réduit la part de bruit.

```cpp
auto next = synth.settings();
next.brightness = 2.0f;
next.noise = 0.6f;
const auto status = synth.setSettings(next);
```

Vérifiez que le résultat vaut `Status::ok`. Les niveaux `harmonics`, `noise` et `attack` acceptent de 0 à 2. `brightness` accepte de −24 à +24 dB par octave. Réglez `pitchCurve` à zéro pour supprimer la courbe de hauteur enregistrée. `speed` règle la vitesse de lecture des trames entre 0,25 et 4 fois la vitesse initiale.

Les réglages rejoignent leur cible en 50 ms environ. Une forte variation de niveau peut encore produire des paliers audibles. Essayez de plus petits changements et écoutez une note tenue.

## Limiter le coût {#limits}

Préparez de 1 à 128 voix et de 1 à 1 024 partiels par note. Par défaut, ces valeurs sont de 16 et 96. Utilisez `setVoiceLimit` et `setPartialLimit` sur le fil audio pour réduire les limites dans les capacités préparées. Les notes remplacées s’éteignent en 5 ms. `activeNotes()` exclut ces fondus. `reset()` coupe immédiatement le son et relève la pédale.

## Changer de modèle {#replace}

Appelez `setModel` et `collect` depuis un seul fil de contrôle. Le fil audio reçoit le changement au prochain appel de `process`.

- `ModelChange::nextNotes` laisse les notes en cours sur leur son initial.
- `ModelChange::heldNotes` applique la modification aux notes tenues si les zones correspondent encore en nombre, en hauteur et en vélocité. Sinon, elles se terminent sur l’ancien son.

`collect()` libère les modèles inutilisés et renvoie le nombre de modèles encore retenus, modèle courant compris. Si `setModel` renvoie `update_queue_full`, laissez avancer la lecture et réessayez plus tard sur le fil de contrôle. N’attendez jamais dans la fonction de traitement audio.

Arrêtez les deux fils avant de déplacer, détruire ou préparer de nouveau l’instrument. Un nouvel appel de `prepare` garde le dernier modèle et réinitialise notes, réglages et limites.
