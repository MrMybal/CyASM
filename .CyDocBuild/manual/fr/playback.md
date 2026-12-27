---
id: playback
title: Jouer une note sur le fil audio
description: Préparer un instrument persistant, placer les événements et relâcher une note par son identifiant.
section: C++
order: 6
parent: integration
sourceRevision: 1
---

## Charger avant de démarrer le son {#load}

Créez un `cyasm::Instrument` en dehors de la fonction de traitement audio. L’application lit le fichier `.cyasm` en mémoire. Passez ses octets et la fréquence d’échantillonnage réelle à cette fonction pendant que les deux fils sont au repos.

```cpp
#include <cyasm/CyASM.h>

cyasm::Status load(cyasm::Instrument& synth,
                   std::span<const std::byte> bytes, double rate) {
    cyasm::Model model;
    auto status = cyasm::readModel(bytes, model);
    if (status != cyasm::Status::ok)
        return status;
    status = synth.prepare(rate, {.voices = 16});
    if (status != cyasm::Status::ok)
        return status;
    return synth.setModel(model.sound);
}
```

Démarrez la lecture uniquement après `Status::ok`. L’instrument conserve le son partagé quand le modèle local sort de portée. En cas d’échec de la lecture, consultez [les erreurs de fichier](doc:files#errors).

## Placer les événements dans un bloc {#events}

Ici, l’application fournit deux canaux de 256 flottants chacun, accessibles en écriture. Envoyez l’attaque une seule fois. À la trame 128, la hauteur visée monte d’un demi-ton. Le rapport s’applique à la note d’identifiant 7.

```cpp
#include <array>
#include <cyasm/CyASM.h>

cyasm::Status firstBlock(cyasm::Instrument& synth,
                         float* left, float* right) noexcept {
    float* channels[]{left, right};
    const std::array events{
        cyasm::Event::noteOn(0, 7, 69, 0.8),
        cyasm::Event::pitch(128, 7, 1.059463)
    };
    return synth.process(cyasm::AudioBlock<float>(channels, 2, 256), events);
}
```

Appelez `process(block)` sans événement pour les blocs suivants. Pour relâcher la note plus tard, passez un tableau contenant `cyasm::Event::noteOff(0, 7)` au début du bloc choisi.

| Événement | Effet |
| --- | --- |
| `noteOn(frame, id, note, velocity)` | Note MIDI de 0 à 127, fractions comprises. Vélocité de 0 à 1. Donnez des identifiants distincts aux notes qui se chevauchent. |
| `pitch(frame, id, ratio)` | 1 donne la hauteur initiale. Le rapport doit rester entre 1/16 et 16. |
| `noteOff(frame, id)` | Relâche la note de cet identifiant. La pédale enfoncée retarde le relâchement. |
| `pedal(frame, down)` | Actionne la pédale de maintien de l’instrument. |
| `EventType::allNotesOff` | Relâche toutes les touches en respectant la pédale. |
| `EventType::allSoundOff` | Coupe tous les sons après un fondu court. |

## Assurer un traitement régulier {#blocks}

Passez un ou deux canaux séparés en `float` ou `double`. CyASM remplace le contenu de la sortie. Effectuez le mixage dans l’application. Les décalages commencent à zéro et doivent rester inférieurs à la longueur du bloc. Triez les événements par décalage croissant en conservant l’ordre des événements simultanés.

Un événement invalide entraîne le refus du bloc entier sans modifier l’état ni la sortie. Contrôlez le statut renvoyé et mettez le tampon de l’application à zéro en cas d’échec. Si la taille des blocs change, recalculez les décalages dans chaque bloc en gardant les mêmes instants absolus.
