# AGENTS.md

## Contexte du fork (à lire en premier)

Ce dépôt est **mon fork** de [`YouBungy/GhostofTsushimaVR`](https://github.com/YouBungy/GhostofTsushimaVR).
Je compte y ajouter ou modifier des choses, et peut-être proposer certaines modifications au
projet d'origine par Pull Request.

- `origin` → mon fork (`phoennx/GhostofTsushimaVR`)
- `upstream` → le projet d'origine (`YouBungy/GhostofTsushimaVR`)

Ce fichier `AGENTS.md` n'existe **que** sur mon `main` (et donc sur `all-features`). Il ne doit
jamais apparaître dans une branche `features/*` ni dans une PR vers `upstream`.

## Workflow de branches (obligatoire)

```text
upstream/main ──┬── features/ma-feature-a ──┐
                ├── features/ma-feature-b ──┼──► all-features   (branche testée sur mon PC)
                └── features/ma-feature-c ──┘
main (mon fork) = upstream/main + AGENTS.md ──► mergé aussi dans all-features
```

1. **Une branche par modification**, toujours nommée `features/<nom-court-en-kebab-case>`.
2. **Les branches `features/*` partent de `upstream/main`, jamais de mon `main`.** Ainsi elles
   ne contiennent jamais `AGENTS.md` et peuvent devenir telles quelles des PR propres vers le
   projet d'origine.

   ```sh
   git fetch upstream
   git switch -c features/<nom> upstream/main
   # ... commits ...
   git push -u origin features/<nom>
   ```

3. **Toutes les features sont ensuite mergées dans `all-features`**, où elles sont regroupées.
   C'est **cette branche que je teste sur mon PC**.

   ```sh
   git switch all-features          # première fois : git switch -c all-features main
   git merge --no-ff features/<nom>
   git push origin all-features
   ```

   `all-features` contient aussi mon `main` (donc `AGENTS.md`). Pour la mettre à jour avec le
   projet d'origine : `git merge upstream/main`.
4. **Ne jamais** merger `all-features` ou `main` dans une branche `features/*`. Si une feature a
   besoin de la dernière version d'upstream, la rebaser : `git rebase upstream/main`.
5. **Ne jamais committer de modifications de code directement sur `main` ou `all-features`.**
   `main` sert uniquement à garder `AGENTS.md` (et à suivre upstream via `git merge upstream/main`).
6. Une PR vers upstream se fait **depuis `features/<nom>` vers `YouBungy/GhostofTsushimaVR:main`**,
   seulement quand je le demande :
   `gh pr create --repo YouBungy/GhostofTsushimaVR --base main --head phoennx:features/<nom>`.
7. Avant de pousser une feature, vérifier qu'elle ne contient rien d'autre que la modification :
   `git diff --stat upstream/main...features/<nom>` (ne doit pas lister `AGENTS.md`).

## Présentation du projet

GoTVR est un mod VR PC non officiel pour **Ghost of Tsushima DIRECTOR'S CUT** (Steam, Windows) :
motion controls, rendu stéréo, full-body VRIK, et un launcher autonome.

- `mod/` — le mod, en C++17 (MinGW / llvm-mingw). Produit `xinput1_4.dll` (chargé par le jeu),
  `HID.DLL` (early loader) et `GoTVRHost.exe` (possède la session OpenXR hors du process du jeu).
  Point d'entrée : `mod/src/gotvr.cpp`, qui inclut de nombreux modules header-only `mod/src/*.h`/`*.inc`.
  Réglages par défaut : `mod/gotvr.ini`.
- `launcher/` — `GoTVRLauncher.exe` (C++ + UI WebView2 dans `launcher/ui/`). Sources dans
  `launcher/src/`, tests dans `launcher/tests/` (`*_test.cpp` et scripts `*.cjs`).
- `tools/` — scripts Python de build, de vérification, d'analyse et leurs tests (`*_test.py`).
- `test/` — petits harnais Windows (self-test / quick-test contre l'exécutable du jeu).
- `deps/` — MinHook (sources) et headers OpenXR, embarqués.
- `DLSS/` — runtime NVIDIA DLSS signé (seule DLL autorisée dans le dépôt).
- `docs/` — `BUILDING.md` (build détaillé) et `RELEASES.md` (pipeline de release).

## Build

Les builds ne lancent ni n'installent le jeu ; toutes les sorties sont ignorées par git.

- Mod (Windows, llvm-mingw x64 + Python 3) :
  `python tools/build.py --compiler "C:/toolchains/llvm-mingw/bin"`
- Mod (Linux/WSL, MinGW-w64) : `sh mod/build.sh` (ou `python3 tools/build.py`)
  → `mod/build/xinput1_4.dll`, `mod/build/HID.DLL`, `mod/build/GoTVRHost.exe`
- Launcher (Windows) :
  ```text
  python tools/fetch_webview2.py
  python tools/build_launcher.py --compiler "C:/toolchains/llvm-mingw/bin" --tests
  ```
- Launcher (Linux) : `python tools/fetch_webview2.py && sh launcher/build.sh`
- Build complet de release (Linux) :
  `sh tools/ci_release.sh /tmp/gotvr-work /tmp/gotvr-out build-local "$(git rev-parse HEAD)"`
- Si un shader AFW est modifié, régénérer le bytecode sous Windows avec `tools/build_afw_shaders.py`.

Voir `docs/BUILDING.md` pour les options (`MH`, `OXR`, `CC`, `CXX`, `STRIP`, `--payload`, etc.).

## Tests

- Tests du launcher : `python tools/build_launcher.py --compiler <llvm-mingw-bin> --tests`
  (dossiers de jeu factices, état isolé, clé de registre temporaire ; ne touche pas aux réglages du jeu).
- Vérifications de combat isolées : `python tools/build_combat_checks.py --compiler <llvm-mingw-bin> --deps deps`
- Tests Python des outils : `python tools/<nom>_test.py` (ex. `python tools/alpha_defaults_test.py`).
- Quick-tests contre le jeu (optionnel, Wine + `GOTVR_TEST_GAME_EXE`) : `sh tools/qt.sh <tests>`.
- Ne jamais lancer le jeu, un simulateur ou une session VR sans que je le demande explicitement :
  le test réel se fait par moi, sur mon PC, avec la branche `all-features`.

## Style de code

- C++17 sans exceptions ni RTTI (`-fno-exceptions -fno-rtti`), compilé avec `-Wall` : ne pas
  introduire de nouveaux warnings.
- Suivre le style existant : modules header-only dans `mod/src/`, commentaires courts expliquant
  le *pourquoi* (adresses, bugs référencés), comportement « fail closed » (build de jeu inconnu →
  passthrough XInput pur, aucun hook).
- Fins de ligne : `*.sh`, `*.py`, `*.yml` en LF. `mod/gotvr.ini` et
  `launcher/ui/defaults/owner-defaults.ini` en **CRLF, octet pour octet** (le launcher vérifie leur
  SHA-256 dans `launcher/src/services.h`) : toute modification de ces fichiers doit mettre à jour
  le hash correspondant.
- Garder les modifications minimales et ciblées : chaque feature doit rester une PR lisible pour
  le mainteneur d'origine.

## Publication et sécurité

- Le dépôt a un garde-fou de publication : `sh tools/check_publish.sh --all` (les nouveaux fichiers
  doivent être stagés avant). Installer le hook pre-push avec `sh tools/install_hooks.sh`.
- Ce garde-fou rejette : binaires (`.dll`, `.exe`, `.zip`, `.log`, ...), images non autorisées,
  fichiers `*HANDOFF*`, adresses e-mail et chemins personnels Windows (dossier utilisateur, bibliothèque
  Steam). Ne jamais écrire de chemin local personnel ni d'e-mail dans les fichiers versionnés.
- Ne jamais committer d'exécutables, de DLL du jeu, de captures ou de logs.
- `launcher/src/update.h` (`update::kRepo`) pointe vers `YouBungy/GhostofTsushimaVR` : ne pas le
  modifier dans une branche `features/*` destinée à une PR.

## CI / releases

- `.github/workflows/release.yml` construit et **publie une release** à chaque push sur `main` qui
  touche le mod, le launcher ou le build (les changements uniquement `docs/` / `*.md` sont ignorés).
- Sur mon fork, ne pas déclencher de release (pas de workflow manuel, pas de code poussé sur `main`).
  Les pushes sur `features/*` et `all-features` ne déclenchent pas ce workflow.

## Commits et Pull Requests

- Messages de commit en anglais, à l'impératif, décrivant le comportement (style des commits upstream,
  ex. « Keep GPU crash tracing buildable with older MinGW SDKs »).
- Avant une PR : build du mod et du launcher OK, tests concernés OK, `sh tools/check_publish.sh --all` OK,
  et le diff contre `upstream/main` ne contient que la feature.
- Ne pas ouvrir de PR vers upstream sans ma demande explicite.
