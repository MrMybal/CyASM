# Développement et provenance de CyASM

État au 27 décembre 2026. Les tests se lancent avec `ctest --preset validation -j 10` ; les noms sont ceux
de `ctest`.

| Étape | État | Ce qui le prouve |
|---|---|---|
| **1. Socle** : CMake, tests, README, licence | Fait | `cyasm_play_note` : un programme lié à `CyASM::CyASM` fabrique un modèle dans le code et en joue une note. Vérifié aussi à la main dans un projet à part : en sous-dossier, et installé avec `find_package` |
| **2. Format `.cyasm`**, C++ et Python, conversion des `.cysound` | Fait | `cyasm_file`, `cyasm_python_file` : mêmes valeurs lues et mêmes octets écrits des deux côtés |
| Les 80 modèles d'usine se convertissent | Fait | `tools/check_cydaw_models.py` : 80 modèles, 4 125 zones, 0 écart. Hors de `ctest`, qui ne dépend pas de CyDaw |
| Les fichiers abîmés sont refusés sans plantage | Fait | `cyasm_damaged` : 20 000 fichiers abîmés et toutes les coupures. `cyasm_forged` : 20 000 contenus faux dont le CRC est juste. Les deux aussi avec AddressSanitizer |
| **3. Instrument** : évènements à l'échantillon près, pédale, hauteur continue, limites | Fait | `cyasm_instrument` : au bit près ce que joue la voix de CyDSP lancée à la même trame |
| Tous les réglages, remplacement du modèle pendant une note | Fait | `cyasm_models`, dont deux fils qui jouent et remplacent en même temps |
| Même son pour toutes les tailles de blocs, sans allocation | Fait | `cyasm_blocks` : exécutions au hasard, identiques au bit près pour des blocs de 1 à 96 000 trames ; 0 allocation, 0 libération |
| Sans clic | Partiel | `cyasm_clicks`. Une limite vient de CyDSP : `harmonics`, `noise` et `attack` avancent par petits paliers ([demande 1](../CyDSPForCyASM.fr.md)) |
| **4. Analyse** : `analyse`, `render`, `evaluate`, `convert` | Fait | `cyasm_python_sources`, `_strings`, `_others`, `_commands`, `_refine` : les contrôles de son de `test_companion.py`, limites inchangées. `_bells` : les partiels des cloches suivis d'une note à l'autre (`align.py`, nouveau) |
| Même niveau en Python et en C++, à 0,1 dB | Fait | `cyasm_python_player_0` à `_2` : 22 notes ; le pire écart est de 0,086 dB, sur une corde |
| **5. Vrais enregistrements** : dix instruments au moins | Fait, sans écoute | `tools/measure_instruments.py`, hors de `ctest` ; résultats dans [Mesures.fr.md](Mesures.fr.md) |

## Fichiers repris de CyDaw

Tous viennent de `tools/companion`, en Python, avec l'accord du propriétaire du 27 décembre 2026. L'historique
de CyDaw ne leur donne qu'un auteur, CyberAlien, et aucun ne contient de code d'un tiers. Aucun fichier C++ n'a
été copié : `SoundModelFile.cpp` et `VoiceAssetsFile.cpp` ont seulement été lus, pour connaître le format.

| Fichier de CyDaw | Dans CyASM | Changements |
|---|---|---|
| `analysis.py` | `python/cyasm/analysis.py` | Dernière trame silencieuse ; hauteur de référence des cloches et niveau du bruit pur corrigés ; plus rapide ; sans les réglages musicaux (ADSR…) destinés au synthé de CyDaw |
| `audio_io.py` | `python/cyasm/audio_io.py` | FLAC, AIFF… en plus si `soundfile` est installé |
| `loss.py` | `python/cyasm/loss.py` | L'écart de timbre en plus |
| `model.py` | `python/cyasm/model.py` | Écrit et lit des `.cyasm` au lieu du JSON |
| `pipeline.py` | `python/cyasm/pipeline.py` | Essaie harmoniques et rapports libres dès qu'il y a un doute ; juge sur 10 s |
| `pitch.py` | `python/cyasm/pitch.py` | Aucun |
| `refine.py` | `python/cyasm/refine.py` | Garde la dernière trame silencieuse |
| `segment.py` | `python/cyasm/segment.py` | Sans CREPE, un composant installé par CyDaw |
| `string_model.py` | `python/cyasm/string_model.py` | Sans le JSON ; ne plante plus sur une note de moins de 12 partiels |
| `synth.py` | `python/cyasm/synth.py` | Un partiel à la fois : plus rapide, même résultat |
| `__main__.py` | `python/cyasm/__main__.py` | Réécrit : quatre commandes, le nom, l'origine et la licence |
| `tests/make_test_notes.py` | `python/tests/made_notes.py` | Aucun, sauf les chemins |
| `tests/test_companion.py` | `python/tests/test_analysis.py` | Sans l'environnement ni `components.json` ; découpé en parties |

Laissés dans CyDaw : `setup_env.py`, `clap_worker.py`, `components.json`. `.clang-format` et le texte de la
licence MIT viennent de CyDSP.
