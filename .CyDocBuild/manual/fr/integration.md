---
id: integration
title: Intégrer CyASM avec CMake
description: Compiler les exemples ou lier la bibliothèque statique à une cible C++20 existante.
section: C++
order: 5
sourceRevision: 1
---

CyASM demande CMake 3.24 ou plus récent et CyDSP 0.7.x. Les préréglages Windows x64 utilisent Visual Studio 2022 avec les outils C++. Le lecteur fonctionne sans Python.

Vérifiez la version dans le `CMakeLists.txt` de CyDSP avant de compiler. La version 0.4.7 ne fournit pas `cydsp/synthesis/SoundModel.h`. Avec une ancienne copie, vous pouvez toujours [analyser vos propres WAV](doc:analysis#takes) et utiliser le lecteur Python.

## Compiler les outils d’exemple {#build}

Placez les dossiers sources `CyASM` et `CyDSP` côte à côte. [Préparez Python](doc:first-note#python) pour inclure les tests d’analyse. Lancez ces commandes depuis `CyASM` avec CMake accessible dans le PATH.

```powershell
cmake --preset validation
cmake --build --preset validation --parallel
ctest --preset validation -j 6
```

Les exécutables Release se trouvent dans `build\validation\Release`. Utilisez `cyasm_play_note` pour [produire un WAV](doc:first-note#recording), puis `cyasm_tool check` pour examiner un modèle. Le préréglage `windows-x64` compile la bibliothèque seule, sans exemples ni tests.

## Ajouter les sources à une application {#sources}

Pour une cible existante nommée `my_app`, placez les deux bibliothèques côte à côte dans le projet parent. Ajoutez ces lignes après la définition de la cible.

```cmake
add_subdirectory(CyASM)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

Indiquez un autre emplacement avec `CYASM_CYDSP_SOURCE_DIR`. Si le projet parent fournit déjà `CyDSP::CyDSP`, CyASM l’utilise directement. Fournissez une version 0.7.x compatible.

## Utiliser les paquets installés {#packages}

Installez les deux bibliothèques dans des préfixes visibles par CMake. Une valeur vide de `CYASM_CYDSP_SOURCE_DIR` sélectionne un CyDSP installé à la configuration de CyASM. Dans l’application qui utilise la bibliothèque, écrivez

```cmake
find_package(CyASM 0.1.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

Incluez `<cyasm/CyASM.h>` et [chargez les octets](doc:playback#load) depuis l’application.
