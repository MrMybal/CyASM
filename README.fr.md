<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel local</a><br>
      <a href="https://github.com/MrMybal/CyASM">GitHub</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>CyASM</strong><br><sub>Python · C++20</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.1.0</strong></a><br><strong><sub>En dévelop&shy;pement</sub></strong></p>
      <sub>Windows x64</sub>
    </td>
  </tr>
</table>

<h1 align="center">CyASM</h1>

**CyASM (CyAudioSyntheticModel) transforme des notes enregistrées en instrument jouable.**
Analysez quelques prises en Python. Intégrez le lecteur C++20 dans une application audio pour
jouer le modèle `.cyasm` en direct, sans lancer Python.

> **0.1.0 · En développement**
>
> Les outils Python fonctionnent seuls. Le lecteur C++ demande **CyDSP 0.7.x**.
> CyDSP 0.4.7 ne fournit pas l’API de modèles sonores nécessaire.
> Consultez les [notes de version et limites](VERSION.fr.md).

## Fonctionnement

Chaque note enregistrée devient une zone avec une hauteur, une vélocité, une attaque et des
trames qui décrivent les partiels et les bandes de bruit. Jouez entre deux zones, faites
glisser une note tout en maintenant une autre ou changez la brillance sans accélérer la prise.

- **Créez un modèle** à partir de WAV séparés ou découpez une prise de notes successives.
- **Écoutez et comparez** avec le lecteur de référence Python. Réservez une hauteur pour
  écouter ce que l’instrument produit entre deux notes enregistrées.
- **Jouez en direct** avec des événements à l’échantillon près, une pédale de maintien,
  la hauteur par note et des limites de voix et de partiels réglables. Le fil audio
  n’alloue ni ne libère de mémoire.
- **Convertissez** les modèles `.cysound` de CyDaw avec `python -m cyasm convert`.

Dans la [comparaison sur quatorze instruments](docs/Mesures.fr.md), 863 Mo de prises ont
donné 13,4 Mo de modèles. Les cloches et les lames demandent souvent des prises plus rapprochées.

---

## Installation

Récupérez les sources et ouvrez PowerShell dans le dossier du projet. Les exemples utilisent Windows x64.

```sh
git clone https://github.com/MrMybal/CyASM.git
cd CyASM
```

### Créer un modèle en Python

Utilisez Python 3.10 ou plus récent. L’installation dans l’environnement virtuel inclut NumPy 1.26 ou plus récent.

```powershell
python -m venv .venv
.venv\Scripts\python -m pip install -e python
.venv\Scripts\python -m cyasm --help
```

Enregistrez un la isolé à 440 Hz dans `a4.wav`. Ces commandes créent le modèle, le jouent
trois demi-tons plus haut pendant deux secondes et le comparent à la prise à sa hauteur initiale.

```powershell
.venv\Scripts\python -m cyasm analyse a4.wav --note 69 --out reed.cyasm --name Reed
.venv\Scripts\python -m cyasm render reed.cyasm --note 72 --held 1 --seconds 2 --out c5.wav
.venv\Scripts\python -m cyasm evaluate reed.cyasm a4.wav
```

Chaque ligne de sortie est un objet JSON. Consultez `analyse --help` pour les options
`--split`, `--partials inharmonic`, `--kind string` ou `--jobs`.
Avec la même commande d’installation modifiable, utilisez `"python[audio]"` pour
d’autres formats d’entrée ou `"python[refine]"` pour l’affinage facultatif avec PyTorch.

### Compiler le lecteur C++

Utilisez CMake 3.24 ou plus récent, Visual Studio 2022 avec les outils C++ et **CyDSP 0.7.x**.
Vérifiez la version dans le `CMakeLists.txt` de [CyDSP](https://github.com/MrMybal/CyDSP)
avant de compiler. Placez les sources compatibles dans `../CyDSP` ou renseignez
`CYASM_CYDSP_SOURCE_DIR`. Une valeur vide sélectionne un paquet CyDSP installé.

Le préréglage de validation utilise l’environnement Python ci-dessus et compile les exemples.

```powershell
cmake --preset validation
cmake --build --preset validation --parallel
ctest --preset validation -j 6
```

Lancez `build\validation\Release\cyasm_play_note.exe reed.wav` pour synthétiser une note sans banque
de sons. Le préréglage `windows-x64` compile seulement la bibliothèque.
Utilisez `validation-asan` pour les tests C++ avec AddressSanitizer.

## Intégrer le lecteur à une application

Pour une cible `my_app` d’un projet parent contenant CyASM et CyDSP côte à côte, écrivez

```cmake
add_subdirectory(CyASM)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

Une fois les deux paquets installés, remplacez `add_subdirectory(CyASM)` par
`find_package(CyASM 0.1.0 CONFIG REQUIRED)`.

1. Lisez le fichier dans l’application et passez ses octets à `cyasm::readModel`. Vérifiez le statut renvoyé.
2. Sur le fil de contrôle, appelez `prepare` à l’arrêt du traitement audio, puis `setModel`.
3. Sur le fil audio, passez des événements ordonnés et un bloc mono ou stéréo à `process`.
   Appelez `collect` sur le fil de contrôle pour libérer les anciens modèles.

Consultez [PlayNote.cpp](examples/PlayNote.cpp) et le [guide du traitement audio](Documentation/Documentation.html#/fr/playback/events).

---

## Licence

CyASM est sous [licence MIT](LICENSE). Les droits sur les enregistrements restent distincts.
Indiquez leur provenance et leurs conditions dans chaque modèle avec `--origin` et `--licence`.

| Bibliothèque · sources | Licence · texte | Utilisation |
| --- | --- | --- |
| [CyDSP 0.7.x](https://github.com/MrMybal/CyDSP) | [MIT](https://github.com/MrMybal/CyDSP/blob/main/LICENSE) | Seule dépendance du lecteur C++. Les composants activés ont leurs propres notices. |
| [NumPy ≥ 1.26](https://github.com/numpy/numpy) | [BSD-3-Clause + notices](https://github.com/numpy/numpy/blob/main/LICENSE.txt) | Analyse et lecteur de référence. Les distributions binaires peuvent inclure d’autres bibliothèques. |
| [PyTorch ≥ 2.2](https://github.com/pytorch/pytorch) | [BSD-3-Clause + notices](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Affinage facultatif. |
| [SoundFile ≥ 0.12](https://github.com/bastibe/python-soundfile) | [BSD-3-Clause](https://github.com/bastibe/python-soundfile/blob/master/LICENSE) | Formats d’entrée facultatifs. |
| [libsndfile](https://github.com/libsndfile/libsndfile) | [LGPL-2.1-or-later](https://github.com/libsndfile/libsndfile/blob/master/COPYING) | Décodage audio avec SoundFile. |
| [setuptools ≥ 68](https://github.com/pypa/setuptools) | [MIT](https://github.com/pypa/setuptools/blob/main/LICENSE) | Construction du paquet Python. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](Documentation/DocData/assets/notices/CyDoc-MIT.txt) | Manuel hors ligne et son générateur. |
| [marked](https://github.com/markedjs/marked) | [MIT + notices](https://github.com/markedjs/marked/blob/v17.0.1/LICENSE.md) | Compilation du Markdown. |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](https://github.com/PrismJS/prism/blob/v1.30.0/LICENSE) | Coloration syntaxique à la génération. |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](https://github.com/evanw/esbuild/blob/v0.25.12/LICENSE.md) | Assemblage du lecteur. |

## Références

Ouvrez [Documentation.html](Documentation/Documentation.html#/fr/overview) depuis une copie
locale en gardant tout le dossier `Documentation/`. GitHub affiche le code source du fichier HTML.

- [Premier modèle](Documentation/Documentation.html#/fr/first-note) · [API C++](include/cyasm/Instrument.h) · [Lecture et écriture](include/cyasm/ModelFile.h)
- [Format du fichier](docs/Format.fr.md) · [Mesures](docs/Mesures.fr.md) · [Développement et provenance](docs/Etapes.fr.md) · [Demandes à CyDSP](CyDSPForCyASM.fr.md)
- [Dépôt](https://github.com/MrMybal/CyASM) · [Suivi des problèmes](https://github.com/MrMybal/CyASM/issues)
