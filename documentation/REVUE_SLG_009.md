# Revue de Sillage avant `slg-009`

Faite les 9 et 10 novembre 2026 sur `sillage/keeloq-rx-lab` (`2cf3fa4ee`), dans une session cloud. **Aucun Flipper n'était joignable :** rien de ce qui suit n'a tourné sur un appareil, rien n'est installé, et aucune version n'est taguée. Ce qui a été vérifié l'a été par les tests natifs, l'audit statique et la compilation.

Les correctifs sont dans les commits `6a0e7af04` à `4ba4bd01f`.

## Ce qui a été lu, et ce qui ne l'a pas été

| Partie | Lecture |
|---|---|
| `lib/subghz/rf_policy/` | Ligne par ligne |
| Verrou dans `targets/f7/furi_hal/furi_hal_subghz.c` et `furi_hal_region.c` | Ligne par ligne |
| `applications/drivers/subghz/cc1101_ext/cc1101_ext.c`, `lib/subghz/transmitter.c` | Les parties du verrou |
| App Sub-GHz : refus, journal d'émission, ligne de commande, scène RPC | Le diff depuis la base Momentum |
| Chaîne des plantages : `furi/core/check.c`, `furi_hal_interrupt.c`, `furi_hal_info.c`, `desktop_scene_fault.c` | Le diff, puis les fichiers de l'écran |
| `applications/settings/dolphin_passport/passport.c` | Ligne par ligne |
| `applications/external/keeloq_rx_lab/keeloq_rx_lab.c` | Ligne par ligne |
| `scripts/sillage_art.py`, `sillage_audit.py`, `sillage_device_check.py`, `sillage_host_tests.sh` | Ligne par ligne, sauf les icônes et les diapositives de `sillage_art.py` |
| Les 271 apps de `applications/external` | Seulement l'ordre de libération à la fermeture, par recherche automatique puis lecture des cas signalés |
| Écran Radio Budget, protection des appairages Bluetooth | Lus, sans constat |

**Pas relu :** les reprises faites à la main depuis Unleashed et l'officiel (arrêt du dictionnaire MIFARE, liste Apps, écran masqué, FeliCa), le chargeur, `rpc_app.c`, Bad-Keyboard, les changements NFC et RFID, le décodeur `hcs301_rx.c` au-delà de ses tests, et les tests unitaires existants. Ces parties restent à relire.

**Pas cherché :** la fuite de 2376 octets de `test_rpc`, le plantage au premier démarrage de `slg-005` et la baisse de mémoire libre. Sans appareil, une hypothèse ne pouvait pas être essayée.

## Constats corrigés

### 1. Une émission ouverte n'était jamais rejugée

**Gravité : haute pour le verrou.** Dans `furi_hal_subghz_policy_tx_open()` (`furi_hal_subghz.c:155` à `2cf3fa4ee`), seul le premier passage en émission lisait la fréquence réglée et le budget. Tant qu'aucun appel `idle`, `rx`, `sleep` ou `reset` ne fermait l'émission, tous les suivants passaient.

Deux conséquences, avec les seules fonctions de l'API du firmware :

- La puce repasse seule au repos à la fin d'un paquet. Réglée ensuite sur une autre fréquence, puis remise en émission, elle émettait hors des bandes, et le temps était compté sur la bande de départ.
- Une porteuse laissée ouverte pouvait être relancée une fois le budget épuisé.

Aucun chemin du firmware lui-même ne fait cela : ils appellent tous `idle` entre deux émissions. Il fallait une app écrite pour.

**Correction :** chaque passage en émission est jugé, sur la fréquence relue dans la puce. `set_tx` puis `start_async_tx` reste une seule émission, tant que la fréquence n'a pas changé. Un refus laisse ouverte, et comptée, une émission déjà en cours : la puce émet peut-être encore. La décision est dans `rf_policy_tx_open()`.

### 2. Un preset pouvait écrire n'importe quel registre

**Gravité : haute pour le verrou.** `furi_hal_subghz_write_preset_reg()` (`furi_hal_subghz.c:375`) n'écartait que la table PA. Un preset vient aussi d'un fichier `.sub` ou de `setting_user` :

- une adresse de commande, comme `STX`, met la puce en émission tout de suite, sur la fréquence que le même preset vient d'écrire
- dans `MCSM1`, le mode « émettre après un paquet reçu » la met en émission depuis la réception, sur n'importe quelle fréquence et hors du compte

`documentation/CONFORMITE_UE.md` affirmait qu'un preset personnalisé ne pouvait pas contourner le contrôle. Le pilote du CC1101 externe, en réception seule, écrivait ses presets sans aucun filtre (`cc1101_ext.c:318` et `:349`).

**Correction :** un preset n'atteint plus que les registres de configuration, jusqu'à `TEST0`, et ce mode de `MCSM1` devient « repos ». Le filtre est `rf_policy_preset_reg_filter()`, utilisé par les deux radios. Les sept presets d'origine passent inchangés : aucun n'écrit `MCSM1`.

Je n'ai pas vu la puce se comporter ainsi : ce constat vient de la lecture du code et de la fiche technique du CC1101. Le test unitaire `subghz_policy_preset_test` le vérifiera sur l'appareil.

### 3. Le pré-contrôle ignorait l'arrondi de la puce

**Gravité : basse, du côté sûr.** `furi_hal_subghz_check_tx()` jugeait la fréquence demandée, et l'émission celle où la puce se règle, jusqu'à 397 Hz plus bas. De 868,162500 à 868,162597 MHz, le pré-contrôle acceptait et l'émission était refusée. Sub-GHz affichait alors « hors des bandes UE » au lieu de la vraie raison.

**Correction :** les deux jugent la fréquence réglée (`rf_policy_tuned_hz()`), et Sub-GHz affiche le motif donné par la radio.

### 4. Trois apps libéraient trop tôt ce que leurs rappels utilisent

**Gravité : moyenne, accès après libération possible à la fermeture.**

- `bt_trigger/bt_trigger.c:131` : la file d'événements était libérée avant le minuteur et l'affichage, qui y écrivent tous les deux.
- `ir_intervalometer/intervalometer.c:787` et `t_rex_runner/trexrunner.c:286` : le mutex que prend le rappel du minuteur était libéré avant le minuteur.

**Correction :** le minuteur part en premier, et BT Trigger libère sa file en dernier. `SILLAGE.md` annonçait 23 apps à relire : une fois écartées les sorties d'erreur d'avant l'affichage, la recherche automatique en signale 6, et le contrôle ajouté à l'audit une septième, BT Trigger. Trois étaient ces défauts. Les quatre autres ont été lues et jugées sans risque : le mutex de la musique de Doom, la file de Metronome, et deux ordres corrects que la recherche lisait mal, dans Asteroids et IR Remote.

### 5. L'écran de plantage affichait le message sans le filtrer

**Gravité : basse.** Le journal remplaçait les caractères non imprimables, l'écran non. Après une mise à jour, le pointeur du message mène dans un autre firmware : l'écran pouvait afficher n'importe quoi.

**Correction :** `fault_text.h` borne et nettoie le message une fois, pour l'écran et pour le journal, ainsi que les lettres du thread.

### 6. Le Passeport ignorait un plantage sans adresse

**Gravité : basse.** Sa page firmware affichait « No crash recorded » dès que l'adresse sauvegardée valait zéro. Après un débordement de pile, le processeur ne peut pas la donner, alors que `device_info` signale bien ce plantage.

**Correction :** la page affiche « Last crash: no address ».

### 7. KeeLoq RX Lab ne suivait pas la charte

**Gravité : basse.** Ses textes à l'écran étaient en français, alors que la charte demande l'anglais. Une touche démarrait et arrêtait la radio en tenant le mutex que le dessin attend.

**Correction :** textes traduits et mesurés avec les polices de l'appareil, radio pilotée une fois le mutex rendu. L'app reste passive.

### 8. La compilation échouait depuis un clone partiel

`scripts/version.py` lisait mal `git remote -v` quand le clone est partiel et que la branche ne suit aucun remote. `fap_dist` et `updater_package` s'arrêtaient à `version.inc.h`. Corrigé.

### 9. Un aperçu de la charte n'était plus à jour

`documentation/da/slide_3.png` datait d'avant le changement de la quatrième diapositive. La commande documentée l'a refait.

## Limites constatées, non corrigées

- **Radio externe :** son pilote est un plugin chargé depuis `/ext/apps_data/subghz/plugins`, sur la carte SD (`lib/subghz/devices/registry.c:26`). Un plugin remplacé échappe à la règle « réception seule ». C'est le cas général des apps installées à la main, déjà décrit dans `CONFORMITE_UE.md`, mais ce pilote n'y était pas nommé.
- **Journal d'émission :** seule l'app Sub-GHz l'écrit (`subghz_i.c`). Une émission lancée par `subghz tx` en ligne de commande ou par une autre app n'y figure pas. Le budget, lui, compte tout.
- **Émission sans signal asynchrone :** le noyau refuse de la relancer sans budget, mais ne coupe toujours pas une puce laissée en émission. C'est déjà écrit dans `CONFORMITE_UE.md`.
- **Tests natifs dans le firmware :** `lib/subghz/SConscript` compile aussi `rf_policy/tests/test_rf_policy.c` pour l'appareil. L'objet n'est pas lié, donc sans effet, mais ce fichier doit rester compilable pour ARM.

## Ce qui a été ajouté

- **Trois animations :** Grain, Marée et Régate, décrites dans [`DIRECTION_ARTISTIQUE.md`](DIRECTION_ARTISTIQUE.md). Le Grain ne sort qu'à partir d'une humeur de 5.
- **`scripts/sillage_art_check.py` :** il vérifie les douze animations contre ce qui se mesure dans la charte.

## Tests

| Test | Avant | Après |
|---|---|---|
| Tests natifs du verrou radio | 2275 contrôles | 48 571 contrôles |
| Tests natifs des aides de l'écran de plantage et du Passeport | aucun | 54 040 contrôles |
| Tests natifs du décodeur HCS301 | inchangés | inchangés |
| Audit statique | 54 contrôles | 64 contrôles |
| Contrôle des animations | aucun | 116 contrôles |
| Tests unitaires sur l'appareil, suite `subghz` | | 2 de plus, écrits et compilés, pas lancés |

Bugs injectés exprès, pour vérifier que les tests voient quelque chose :

| Code visé | Injectés | Détectés |
|---|---|---|
| Nouvelles règles du verrou radio | 25 | 25 |
| Ordre de libération des apps, dans l'audit | 16 | 16 |
| Aides de l'écran de plantage et du Passeport | 23 | 23 |
| Règles de la charte, dans le contrôle des animations | 36 | 35 |

La violation non détectée : Kelvin coupée de 20 images. Le contrôle ne voit un saut de boucle que s'il dépasse le plus grand pas ordinaire de l'animation, et ceux de Kelvin sont grands.

Les seuils du contrôle des animations ont été réglés sur les neuf animations de `slg-008`. Ils écartent une animation bruitée ou saccadée, ils ne disent pas si elle est réussie.

## Vérifié ici

- `sh scripts/sillage_host_tests.sh`, avec ASan et UBSan : 0 échec
- `python3 scripts/sillage_audit.py` et `python3 scripts/sillage_art_check.py` : tous les contrôles passent
- `./fbt lint` et `./fbt lint_py` : aucune erreur
- `./fbt fap_dist` : 271 apps compilent
- `./fbt updater_package` : réussi, 211 pages de flash, les trois animations empaquetées (13 à 14 Ko chacune)
- `./fbt FIRMWARE_APP_SET=unit_tests updater_package` : réussi

Les images des animations ont été relues sur des planches agrandies, pas sur le LCD.

## À faire sur un Flipper

1. Sauvegarder `/int` et la comparer au md5, puis installer le paquet compilé depuis cette branche.
2. `scripts/sillage_device_check.py --refusals` : 10 refus attendus.
3. Firmware de test, suite `subghz`, sans la suite `bt` : les deux nouveaux tests sont `subghz_policy_retune_test` et `subghz_policy_preset_test`. Ils gardent le chemin d'antenne isolé. Le premier prend quelques millisecondes du budget de 433 MHz.
4. Une émission autorisée à 433,92 MHz depuis Sub-GHz doit toujours partir : c'est le chemin que le correctif 1 touche.
5. Ouvrir puis fermer BT Trigger, IR Intervalometer, T-Rex Runner et KeeLoq RX Lab, et regarder chaque écran de KeeLoq RX Lab.
6. Trois captures de chaque nouvelle animation avec `scripts/sillage_screen.py`, et la cadence mesurée. Pour voir le Grain sans attendre une humeur de 5, activer `Unlock Anims` dans Momentum.
7. Crash Test, entrée `NULL pointer` : l'écran, la ligne de `/ext/sillage/crashes.log` et la page firmware du Passeport.
