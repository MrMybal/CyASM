---
id: files
title: Lire et écrire les fichiers .cyasm
description: Conserver les crédits des prises et réagir à un refus sans perdre le modèle précédent.
section: Référence
order: 8
sourceRevision: 1
---

## Décrire la source {#metadata}

Un `cyasm::Model` contient des métadonnées UTF-8 et un son `sound` partagé et immuable. Renseignez `--name`, `--origin` et `--licence` pendant l’analyse. Par défaut, l’origine reprend les noms des fichiers. La conversion accepte aussi `--origin` et `--licence`. Une licence vide indique que les conditions sont inconnues.

Indiquez les conditions réelles des enregistrements. Un modèle peut contenir le début d’une prise. Vérifiez les autorisations de la source avant de le partager.

## Échanger les octets {#buffers}

L’application ouvre et enregistre les fichiers. En dehors du traitement audio, utilisez `readModel(bytes, model)` pour valider un tampon complet. Pour écrire un modèle chargé avec succès, fournissez un vecteur de sortie.

```cpp
std::vector<std::byte> bytes;
const auto status = cyasm::writeModel(model.info, *model.sound, bytes);
```

Enregistrez les octets uniquement après `Status::ok`. Par défaut, les tables sont compactées uniquement lorsque les valeurs peuvent être reconstruites à l’identique. Passez `{.rounded = true}` en quatrième argument pour permettre un arrondi. Un échec de lecture ou d’écriture laisse la destination intacte.

## Comprendre un refus {#errors}

La version 1 du format commence par un en-tête de 24 octets contenant la signature, la version, la taille et le CRC-32. Utilisez `cyasm::readErrorText(status)` pour obtenir une explication lisible.

| Statut | Vérification |
| --- | --- |
| `unsupported_format` | Vérifiez la signature. Un `.cysound` demande une [conversion](doc:compare#convert). |
| `incompatible_version` | Ouvrez le fichier avec un lecteur adapté à sa version. Conservez l’en-tête intact. |
| `end_of_stream` | Lisez le fichier entier ou récupérez une copie complète. |
| `io_error` | Vérifiez la longueur et l’intégrité du transfert. |
| `invalid_argument` | Les données ne peuvent pas être jouées. Recréez le modèle depuis les prises d’origine. |
| `allocation_failed` | Libérez de la mémoire côté contrôle avant de réessayer. |

Gardez le son actuel jusqu’à la lecture réussie du modèle de remplacement. Choisissez ensuite [comment changer de modèle](doc:controls#replace).
