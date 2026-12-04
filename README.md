# Bafouille

Plugin VST3 (Windows x64) de **bégaiement vocal sur le temps**, pour Cubase et tout hôte VST3. Interface en français.

Il répète un mot d'une voix pour que les répétitions tombent pile sur la grille du projet (inspiré du principe de StutterVox).

## Utilisation

1. **Capturer** : cliquez sur « Capturer » puis lancez la lecture de la voix. Le tempo est lu depuis l'hôte. On peut aussi charger ou déposer un fichier audio.
2. **Choisir le mot** : les mots sont détectés automatiquement. Cliquez sur un mot, ou tracez une zone à la souris.
3. **Régler** : répétitions (2, 4 ou 8), débit (1/4, 1/8, 1/8T, 1/16), fondu (entrée ou sortie), panoramique alterné, effets Téléphone, Chorus et Backverb.
4. **Glisser** : faites glisser la forme d'onde du résultat sur une piste audio. Le début du clip se cale sur le temps.

« Écouter » joue le résultat ; « Avant / Après » compare avec la voix originale ; « Avec battue » ajoute un clic sur chaque temps.

Le Backverb ajoute une montée de réverb inversée après les répétitions, qui finit pile sur le temps suivant.

Les fichiers sont écrits en WAV 24 bits dans `Documents\Bafouille\Rendus`. Les préréglages utilisateur sont dans `AppData\Bafouille\Presets`.

## Compilation

JUCE 7.0.12 (placé dans `../JUCE`, ou indiquez `-DJUCE_DIR=...`), compilation croisée Windows avec llvm-mingw (variable d'environnement `LLVM_MINGW`).

```
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
ninja -C build-win
```

Tests : `test/t.cpp` (moteur) et `Source/Snapshot.cpp` (banc d'essai Linux avec `-DBAFOUILLE_SNAPSHOT=ON`).

## Licence

GPLv3 (JUCE utilisé sous GPLv3).
