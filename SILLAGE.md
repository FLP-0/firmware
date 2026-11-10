# Sillage : origine, modifications et crédits

**Sillage est une version modifiée de Momentum Firmware, sous licence GPL-3.0, sans aucune garantie.** Modifications datées du 2 novembre 2026, détaillées ci-dessous et dans l'historique git. Le texte de la licence est dans [`LICENSE`](LICENSE).

Sillage n'est affilié ni à Flipper Devices, ni à Momentum, ni à Unleashed, ni à RogueMaster.

## Travaux des 9 et 10 novembre 2026, avant `slg-009`

Une revue du firmware et ses suites, faites dans une session cloud **sans Flipper** : rien de cette section n'a tourné sur un appareil, rien n'est installé, et aucune version n'est taguée. Le détail, les preuves et ce qui n'a pas été relu sont dans [`documentation/REVUE_SLG_009.md`](documentation/REVUE_SLG_009.md).

**Ce qui change :**
- **Verrou radio :** chaque passage en émission est jugé sur la fréquence relue dans la puce, même avec une émission déjà ouverte. Un preset ne peut plus écrire que les registres de configuration, pour la radio interne comme pour l'externe. Le pré-contrôle juge la fréquence où la puce se règle vraiment. La revue avait trouvé trois façons de contourner le verrou sans sortir de l'API du firmware.
- **Trois apps :** BT Trigger, IR Intervalometer et T-Rex Runner libèrent leur minuteur avant ce que son rappel utilise.
- **Plantages :** l'écran affiche le même message nettoyé que le journal, et le Passeport signale un plantage dont l'adresse n'a pas pu être gardée.
- **KeeLoq RX Lab :** textes en anglais à l'écran, radio pilotée hors du mutex du dessin. L'app reste passive.
- **Animations :** Grain, Marée et Régate s'ajoutent aux neuf. Le Grain ne sort que si la mer du Passeport n'est plus calme.
- **Vérifications :** `scripts/sillage_art_check.py` contrôle les animations contre la charte, l'audit passe de 54 à 64 contrôles, et les tests natifs de 2275 à plus de 100 000 contrôles.

**Vérifié dans cette session :** tests natifs avec ASan et UBSan, audit, contrôle des animations, `./fbt lint`, `lint_py`, `fap_dist`, `updater_package` et la compilation du firmware de test.

**Pas encore vérifié, faute d'appareil :**
- tout le verrou modifié : les refus, une émission autorisée, et les deux nouveaux tests de la suite `subghz`
- les trois animations sur le LCD, et leur cadence
- les quatre apps touchées, l'écran de plantage et la page firmware du Passeport
- le comportement du CC1101 décrit au constat 2 de la revue, qui vient de sa fiche technique et non d'un essai

## Ajout du 6 novembre 2026 : KeeLoq RX Lab

Une application externe de réception passive HCS301 est ajoutée dans
[`applications/external/keeloq_rx_lab`](applications/external/keeloq_rx_lab/README.md).
Elle analyse l'enveloppe radio de 66 bits et affiche les champs publics ainsi que
le bloc opaque de 32 bits. Elle ne déchiffre pas ce bloc, ne prédit aucun code et
n'émet aucun signal. Les contrôles radio du noyau ne changent pas.

Les tests natifs du décodeur font partie de `scripts/sillage_host_tests.sh`.
Un workflow dédié compile sa FAP et vérifie ses imports. La validation sur un
appareil réel reste à effectuer ; cet ajout ne crée pas de nouvelle version
stable ni de paquet de mise à jour.

Cette contribution a été préparée avec OpenAI Codex, à la demande du propriétaire
du fork privé, sous GPL-3.0-only. La politique et les crédits amont sont conservés.

## Réalisé avec une IA, malgré la politique de Momentum

Ce fork a été réalisé avec Claude (Anthropic). Les commits concernés portent la ligne `Co-Authored-By`.

Le fichier [`AGENTS.md`](AGENTS.md) de Momentum demande aux IA de ne rien générer ni modifier dans ce code, et de prévenir leur utilisateur. Le propriétaire de ce dépôt en a été informé et a choisi de continuer pour un fork privé. Ce choix ne correspond donc pas à ce que souhaitent les mainteneurs de Momentum. Le fichier reste en place, sans modification.

**Rien de ce dépôt ne doit être proposé à Momentum :** ni pull request, ni issue, ni correctif. Si tu réutilises ce code ailleurs, garde cette mention.

## Sources

| Source | Référence | Date | Utilisation |
|---|---|---|---|
| [Momentum](https://github.com/Next-Flip/Momentum-Firmware), branche `dev` | `d3f89dfe2e` | 18 août 2026 | Squelette, historique complet importé |
| [Officiel](https://github.com/flipperdevices/flipperzero-firmware) `1.5.1` | `9e810dc399` | 15 oct. 2026 | `git merge` |
| [Unleashed](https://github.com/DarkFlippers/unleashed-firmware) `unlshd-094` | `2f62b3ab5d` | 14 oct. 2026 | 44 commits choisis, en `cherry-pick -x` |
| [RogueMaster](https://github.com/RogueMaster/flipperzero-firmware-wPlugins), branche `420` | `99930e2fe6` | 1er nov. 2026 | Lecteur de bobines Bambu |
| [Momentum-Apps](https://github.com/Next-Flip/Momentum-Apps) | `55a446b1b` | | Copie sélectionnée dans `applications/external` |

L'API du firmware est en version 88.6, contre 87.1 pour Momentum et 88.2 pour l'officiel 1.5.1.

## Ce qui a été ajouté depuis les autres firmwares

- **Officiel 1.5.1 :** toute la version, dont le passage à l'API 88 et les correctifs NFC et stockage.
- **Unleashed, fiabilité :**
  - EMV : longueurs bornées, côté carte et côté fichier
  - Type 4 Tag : plantages et écritures corrigés
  - parseurs de cartes : fuites mémoire et doubles libérations corrigées
  - NFC, RFID et iButton : le nouveau fichier est écrit avant de supprimer l'ancien
  - Sub-GHz : corruption des fichiers RAW, émission sans fin via RPC, état de l'analyseur de fréquence, plantage de `subghz chat`
  - RPC : plantage sur un statut de chargement non géré
  - RFID : lecture des T5577 contenant plusieurs ID EM4100, lecture des cartes Keri, lecture des cartes Indala 224 au contenu entièrement à zéro
- **Unleashed, fonctions :**
  - NFC : MIFARE Plus SL3 et 2K SL1, MIFARE Ultralight AES, Ultralight C dans Add Manually, affichage du mot de passe et du PACK lus
  - RFID : écriture sur Hitag micro, effacement des T5577, saisie manuelle par code site et numéro, lecture HID
  - iButton : choix des types de blancs à essayer en écriture
- **RogueMaster :** lecture des bobines Bambu dans NFC (plugin d'U-Zyn Chua, projet flipper-bambu).
- **Unleashed et branche `dev` de l'officiel, repris pour `slg-003` :**
  - Sub-GHz : les 6 tests qui échouaient (Linear Delta 3, Holtek, Marantec24, `subghz_test`), les tampons trop courts de CAME Atomo, Dooya, Power Smart, Somfy Keytis et Somfy Telis, le rejet des faux positifs Ansonic et la lecture CAME TWEE
  - stockage : correctifs FatFs R0.12c, dont les fichiers vides sur une carte exFAT fragmentée
  - NFC : refus des lectures et écritures Ultralight au numéro de page maximal
  - RFID : durées de capture exactes, lecture FDX-B, noms longs, 992 octets de flash gagnés
  - interface : un écran masqué ne redessine plus par-dessus celui du dessus, écran de réussite iButton
  - noyau : lecture des décimaux sans `strtod`, 7424 octets de flash gagnés
- **Branche `dev` de l'officiel et d'Unleashed, repris pour `slg-008` :**
  - NFC, officiel : émulation FeliCa Standard (`a43a52778`), clé système (`ad3d55bac`) et commandes (`3fb1d5172`)
  - NFC, Unleashed : arrêt de l'attaque par dictionnaire MIFARE une fois la carte lue, porté à la main depuis `7db0c26d0`
  - interface, Unleashed : liste Apps gardée en vie au retour d'une app (`b73694423`), fin du correctif d'écran masqué (`01307e910`)
  - coquilles, officiel (`66613d2b4`)

## Ce qui est propre à Sillage

- **Verrou radio dans le noyau :** fréquence, temps d'émission par bande, puissance, CC1101 externe en réception seule, codes tournants en lecture seule. Le détail et ses limites sont dans [`documentation/CONFORMITE_UE.md`](documentation/CONFORMITE_UE.md).
- **Budget radio qui survit au redémarrage :** depuis `slg-003`, voir [`documentation/CONFORMITE_UE.md`](documentation/CONFORMITE_UE.md).
- **Budget radio :** temps restant par bande et dernier refus, dans le menu `Momentum > Protocols > Radio Budget` et sur une page du Passeport (gauche et droite).
- **Refus expliqués :** Sub-GHz indique la cause (fréquence, bord de bande, budget et attente en minutes, module externe, code tournant).
- **Journal d'émission :** désactivé par défaut, `Sub-GHz > Radio Settings > TX Journal`. Il écrit la date, la fréquence, la durée et le résultat dans `/ext/subghz/tx_journal.log`, avec rotation à 64 Ko. Seule l'app Sub-GHz l'écrit : une émission lancée par la ligne de commande ou par une autre app n'y figure pas.
- **Passeport en 3 pages :** clic droit depuis l'accueil, puis gauche et droite pour changer de page. Identité, budget radio en jauges de chevrons mises à jour en direct, et état du firmware.
- **Journal des plantages :** à la fermeture de l'écran de plantage, une ligne dans `/ext/sillage/crashes.log` donne la date, la version, le message, les adresses, le thread et le temps depuis le démarrage. Au-delà de 16 Ko, le fichier devient `crashes.old.log`.
- **Mention légale :** premier écran de `Settings > About`.
- **Identité visuelle :** un pack `Sillage`, des écrans de démarrage et de mise à jour, tous dessinés par `scripts/sillage_art.py`. La charte est dans [`documentation/DIRECTION_ARTISTIQUE.md`](documentation/DIRECTION_ARTISTIQUE.md).
- **Appairages protégés :** seule l'instance liée au tampon de la pile Bluetooth peut effacer les appairages. La suite `bt` utilise son propre tampon, et ne devrait donc plus les effacer.
- **`loader open` :** indique quand une app attend une réponse sur l'appareil, au lieu de sembler bloqué.
- **Outils :** `scripts/sillage_device_check.py` lit l'état de l'appareil sans rien émettre, et `scripts/sillage_screen.py` enregistre son écran en PNG.
- **Nom :** origine `Sillage`, versions `slg-001`, `slg-002`… Les chemins internes Momentum et l'app de réglages ne changent pas, pour garder ta carte SD et tes Asset Packs.
- **Vérifications :** `scripts/sillage_host_tests.sh`, `scripts/sillage_audit.py`, `scripts/sillage_art_check.py` et de nouveaux tests unitaires Sub-GHz.

## Ce qui a été retiré, et pourquoi

Le périmètre retenu est « audit de son propre matériel ». Les apps ci-dessous sont absentes du dépôt. Rien n'empêche techniquement d'en réinstaller : ce choix limite ce que le firmware fournit, il ne décide pas de ce qui est légal.

| Motif | Apps |
|---|---|
| Attaques Wi-Fi | `esp8266_deauth`, `wifi_deauther`, `evil_portal`, `ghost_esp`, `flipper_blackhat`, `wifi_marauder_companion`, `mayhem_marauder` |
| Attaques BLE et 2,4 GHz | `ble_spam`, `nrf24mousejacker`, `nrf24sniff`, `nrf24scan` |
| Attaques Sub-GHz | `subghz_bruteforcer`, `proto_pirate`, `meal_pager`, `chief_cooker`, `rolling_flaws` |
| Force brute, relais, clés | `ulc_brute`, `ulc_relay`, `ulcfkey`, `mifare_fuzzer`, `multi_fuzzer`, `combo_cracker`, `sentry_safe`, `em4100_generator` |
| Clonage de badges et d'accès | `saflip`, `seos`, `seader`, `picopass`, `magspoof`, `weebo`, `ami_tool` |
| Émission radio impossible à contrôler | `fm_transmitter`, `hc11_modem`, `nrf24batch`, `uhf_rfid`, `simultaneous_rfid_reader` |
| Vie privée | `wardriver`, `pocsag_pager`, `mayhem_nannycam` |
| Usage non confirmé | `lidar_emulator` |

**Fonctions retirées :**
- déblocages Bypass et Extend, multiplicateur de compteur (les fonctions restent exportées, sans effet, pour que les FAP se chargent)
- `Signal Settings`, `Counter Incr.`, `Repeater`, et l'ajout manuel de protocoles dynamiques
- MAC et VID/PID personnalisés de Bad-Keyboard (le changement de nom reste)
- binaires Marauder et Wardriver de l'ESP Flasher (le flash manuel reste)
- app de débogage `subghz_test`, qui maintenait la puce en émission
- workflows GitHub de Momentum, qui dépendent de son infrastructure et de ses secrets

**Conservés à ta demande :** MFKey et NFC Magic, à réserver à tes propres cartes.

**Retiré car incompatible :** `cli_bridge` utilise des en-têtes internes (`cli/cli_i.h`) qui n'existent plus dans l'API actuelle.

**Réactivé :** `mtp` (transfert USB). Son manifeste portait un identifiant commençant par un point, ce qui l'empêchait de compiler et indique probablement que Momentum-Apps l'avait désactivée. Elle compile avec une copie locale de son icône, mais n'a jamais été lancée sur un appareil.

## Ce qui n'a pas été repris

- **Fusion complète d'Unleashed :** elle produisait 296 conflits. Seuls des commits choisis ont été repris.
- **Commits d'Unleashed en conflit avec le code de Momentum, à reprendre à la main :**
  - `014eeb2f8` et `ea01dfccf` filtre des doublons en lecture Sub-GHz, impossible à tester sans source radio
  - `f587620ec` second écran du menu rapide
  - `49238e1bd` et `65d271d75` écriture EM4100 sur ID8268 et Hitag S
- **Écartés en préparant `slg-008`, car trop gros pour être vérifiés :**
  - Type 4 NFC `3d00da983` (32 conflits)
  - application T5577 `1672f7c54` (58 fichiers)
  - mémoire Sub-GHz `1804b3982` (13 conflits)
  - archive et navigateur `a23fea874` (10 conflits)
  - DESFire Light `5f8727ae0`, FDX-B `525dcce0e`, `e1ebaa318` (conflits)
- **Écartés en préparant `slg-008`, car hors périmètre :** identité BadUSB `918c33b22`, Security+ `356b15e31`, Sniff Password et dictionnaires T5577.
- **Inutile :** `baa079f5f` et `66435ce29`, animation de chargement des apps. Le menu de Momentum l'affiche déjà.
- **Déjà présents par l'officiel :** `38ba133f3` et `4e8b746fd`.
- **Scènes NFC en plugins (Unleashed) :** pas tenté, à cause du risque de conflit.
- **RogueMaster :**
  - le passeport multi-pages, car il embarque environ 150 images dont des personnages protégés
  - le Game Mode, pas porté dans cette version
  - les parseurs `andalucia.c` et `trea.c`, car ils dérivent des clés de cartes de transport de tiers, hors du périmètre

## Écarts par rapport au plan initial

- **`TX Power` reste :** ce réglage ne peut que baisser la puissance par rapport à l'origine.
- **Retraits en plus :** `Repeater`, `Signal Settings`, `em4100_generator`, `rolling_flaws`, les binaires de l'ESP Flasher et `subghz_test`.
- **Budget :** la limite légale moins 0,5 s, pour couvrir le temps d'arrêt.
- **Texte de référence :** la décision (UE) 2025/105 a remplacé l'annexe visée au départ. Les valeurs des deux bandes utilisées n'ont pas changé.
- **Signaux hors bande :** un fichier sauvegardé hors des bandes UE s'ouvre, seul l'envoi est refusé.
- **Passeport :** trois pages d'origine (identité, budget radio, état du firmware) remplacent celui de RogueMaster.
- **Usurpation :** la scène Spoof de Momentum n'avait pas d'écran MAC ou numéro de série à retirer.

## Vérifications de `slg-008`

`slg-008` est une grosse mise à jour, préparée et testée la nuit du 3 au 4 novembre 2026. Le propriétaire du dépôt dormait et avait approuvé d'avance ce qui serait proposé, y compris les installations sur son Flipper. Le plan est dans [`documentation/PLAN_SLG_008.md`](documentation/PLAN_SLG_008.md).

**Ce qui change :**
- **Animations :** les 9 sont redessinées, à 4 images/s au lieu de 6 à 8, avec des silhouettes pleines et une trame fixe. Les règles sont dans la charte. Le Phare ne tourne plus comme une hélice, et le bruit de pixels d'Écoute, de Banc et d'Abysse a disparu.
- **Logo :** logotype plus grand au démarrage, écran de mise à jour retravaillé, indicateur de chargement redessiné.
- **Passeport :** carte redessinée en 3 pages signalées à l'écran (identité, budget radio en jauges, état du firmware), mises à jour en direct.
- **Journal des plantages :** une ligne par plantage dans `/ext/sillage/crashes.log`.
- **NFC :** émulation FeliCa Standard, arrêt de l'attaque par dictionnaire MIFARE une fois la carte lue.
- **Liste Apps :** elle revient sur l'app qu'on vient de quitter.
- **Revers RB2 :** le décodeur se cale maintenant sur le blanc entre deux trames. Il se calait aussi sur les longs bas internes, et comptait un bit de trop par trame : il ne relisait rien de nos 3 répétitions, et lisait 1 trame sur 47 de la capture du dépôt. Une transcription de l'automate en lit 42 sur 47, avec la même clé. Seule la réception change.
- **Choix `Default` du pack :** gauche et droite sur l'écran Graphics enregistraient encore une valeur vide. Le correctif de `slg-005` ne couvrait que la liste des packs.
- **6 apps :** Atomic Dice Roller, Geiger Counter, Pong, NRF24 Channel Scan, Timelapse et Rubik's Cube Scrambler libèrent leur file et leur mutex après le view port, pour éviter un accès après libération à la fermeture.
- **Test aléatoire Sub-GHz :** le compte attendu passe de 328 à 357. Le commit d'origine (`1cdda9a44`) prévient que ce nombre change avec les correctifs de protocoles, et il donne 357 sur 3 compilations de suite. Je n'ai pas de décompte par protocole d'avant ces correctifs pour expliquer chaque signal de plus.

**Sur le Mac :** les 2275 contrôles du module radio, l'audit statique, `./fbt format`, `format_py`, `lint` et `lint_py` passent.

**Tests unitaires, sur un vrai Flipper :** 28 suites sur 29 passent sur le code final, avec 0 échec. La suite `bt` n'a volontairement pas tourné, car elle touche aux appairages. `test_subghz` passe entièrement pour la première fois.

**Fuite restante :** `test_rpc` passe, mais perd 2376 octets à chaque passage (3 passages de suite, 7,2 Ko au total), sans thread résiduel. La cause n'est pas trouvée. Elle ne touche pas ce que j'ai pu essayer d'une connexion réelle : des sessions USB répétées n'ont pas de perte qui s'accumule, avec ping, infos, lecture, écriture, renommage, suppression, md5, flux d'écran et données invalides. Deux sessions simultanées, seul chemin du test que je n'ai pas pu reproduire, restent à vérifier.

**Sur un vrai Flipper, avec la dernière version avant le tag (même code, seule la documentation change) :**
- **Refus radio :** 6 refus sur 6. Le script n'essaie les 4 de la marge que sur une version taguée.
- **Animations :** les 9 s'affichent correctement, avec 3 captures chacune. Le flux d'écran mesure 4,05 images/s sur 20 s, sans écart au-dessus de 300 ms. Les plus lourdes pèsent 18 Ko, contre 49 Ko pour la plus lourde de l'officiel.
- **Passeport :** le clic droit l'ouvre depuis l'accueil, les pages défilent dans les deux sens, Back revient à l'accueil, et le compte à rebours du budget avance. Une bande inutilisée affichait un chevron vide, c'est corrigé et revu à l'écran.
- **Budget radio :** les 868 MHz épuisés par `test_subghz` sont restés épuisés après l'installation et plusieurs redémarrages (`wait 42 min`, puis `wait 17 min`).
- **Liste Apps :** menu, Apps, Games, ouverture de 4 in a Row, retour sur la même ligne.
- **Journal des plantages :** une vraie faute `NULL pointer` volontaire a donné le bon écran, puis `"NULL pointer dereference" PC=08080FEE LR=2001034D thread=Cras uptime=262s` dans le fichier.
- **60 apps ouvertes puis fermées :** dont les 6 corrigées, NFC, 125 kHz RFID, Sub-GHz, iButton, Infrared, Momentum, NFC Magic et MFKey. Aucun redémarrage, aucune perte de mémoire de plus de 512 octets.
- **`Default` :** choisi avec la touche gauche, il tient après un vrai redémarrage, avec les animations de base. Remettre Sillage ramène le pack.

**Sous `slg-008`, installé le 4 novembre 2026 depuis le paquet de `releases/` :**
- **Installation :** la version, l'API 88.6 et la région EU sont correctes. La sauvegarde de `/int` a été comparée à l'appareil au md5, et ses 12 fichiers ont gardé leur taille après l'installation.
- **Premier démarrage :** aucun plantage enregistré.
- **Refus radio :** `sillage_device_check.py --refusals` obtient 10 refus sur 10, dont 4 dans la marge. Le budget de 433 MHz reste à 359/359 s, et Radio Budget affiche `Refused 868.54: band edge`. C'est la réponse du Flipper : rien n'a été mesuré à la réception.
- **Passeport :** la page du firmware affiche `slg-008`, l'API 88.6 et le dernier plantage.
- **18 apps ouvertes puis fermées :** dont les 6 corrigées et les apps principales, sans redémarrage. Le scanner NRF24 a d'abord montré 7,8 Ko de moins, sans que cela se reproduise sur 5 nouvelles ouvertures. Le rechargement d'une animation est probable, mais pas démontré. La mémoire libre revient à 122 Ko.

**Pas encore vérifié :**
- le logo de démarrage sur l'écran : il s'affiche avant l'interface, et le flux d'écran ne peut pas le capturer
- la netteté et la fluidité à l'œil : je n'ai aucun moyen de voir le vrai LCD
- l'émulation FeliCa et l'arrêt du dictionnaire MIFARE : ni carte, ni lecteur
- Revers RB2 avec une vraie télécommande : seulement une capture du dépôt et notre encodeur
- la reconnexion Bluetooth, le message de marge dans Sub-GHz, et une émission autorisée vue à la réception
- la cause du plantage au premier démarrage de `slg-005`, qui ne s'est pas reproduit

## Vérifications de `slg-007`

`slg-007` reprend `slg-006` pour aider à trouver le plantage de `slg-005`. Il tourne sur un vrai Flipper depuis le 3 novembre 2026. **Il ne corrige pas ce plantage, dont la cause reste inconnue.**

- **Adresse du plantage :** le firmware garde l'adresse du code fautif (PC), l'adresse de retour (LR), les 4 premières lettres du thread et le temps depuis le démarrage, dans 4 registres RTC qui survivent au redémarrage.
- **Écran de plantage :** il affiche ces valeurs, et son titre passe à une ligne, « Flipper crashed », pour leur laisser la place.
- **`device_info` :** il garde ces valeurs après la fermeture de l'écran, sous `firmware_fault_pc`, `_lr`, `_thread` et `_uptime`. `sillage_device_check.py` les affiche.
- **Radio Budget :** un refus tient sur une ligne, comme `Refused 868.54: band edge`, et ne passe plus sous le bouton OK. Tous les motifs étaient assez longs pour l'atteindre.
- **Crash Test :** cette app de debug gagne un plantage `NULL pointer`, dans le `strlen` du firmware, pour vérifier l'enregistrement. Elle n'est pas dans le paquet, et ce test a été corrigé après le tag `slg-007` sans toucher au paquet.

Pour retrouver le code à partir des adresses de l'écran, avec la version qui a planté :

```bash
python3 scripts/sillage_crash.py slg-007 <PC> <LR>
```

Le dossier de `releases/` contient le fichier ELF nécessaire, à partir de `slg-007`.

**Limites :**
- seul le dernier plantage est gardé
- une adresse en RAM (`2…`) désigne le plus souvent une app, et le script ne peut pas nommer sa fonction
- le PC n'est pas connu si le processeur n'a pas pu écrire sur la pile, ce qui arrive lors d'un débordement de pile
- après une « imprecise » BusFault, le PC est un peu plus loin que le code fautif

**Sur le Mac :**
- **Compilation :** le firmware fait 210 pages de flash.
- **Tests et audit :** les 2275 contrôles du module radio et l'audit statique passent. `./fbt lint` ne signale rien.
- **`./fbt lint_py` :** il échoue uniquement sur le format de `scripts/sillage_art.py`, arrivé avec `slg-006`.
- **Code généré :** relu au désassembleur. L'entrée des 4 gestionnaires de faute choisit la bonne pile, et le PC et le LR sont lus aux bons décalages.
- **Écrans :** un aperçu dessiné avec les vraies polices montre 3 lignes qui tiennent, la plus large à 119 pixels. D'après le calcul, un message trop long pour une ligne, avec PC et thread, touchera le titre de 3 pixels.

**Sous `slg-007` :**
- **Installation :** elle a pris environ 4 min 30. La version, l'API 88.5 et la région EU sont correctes. La sauvegarde de `/int` a été comparée à l'appareil au md5, et ses 11 fichiers ont gardé leur taille après l'installation.
- **Premier démarrage :** aucun plantage enregistré, contrairement à `slg-005`. Ce n'est qu'un seul essai.
- **Vraie faute `NULL pointer` :** l'écran affiche `PC 0808032E LR 2000C1ED` et `Cras, 110 s after boot`. Le PC tombe dans `strlen` (`0808032C` à `0808033C` dans l'ELF), le LR dans l'app, et le temps correspond à l'horloge. `sillage_crash.py` nomme `strlen`, sans numéro de ligne. Les valeurs restent dans `device_info` une fois l'écran fermé.
- **`furi_crash` :** mon premier essai a raté, car le compilateur avait retiré l'appel à `strlen` : l'app est tombée sur son message d'échec. Il a au moins vérifié ce chemin, avec `PC 2000DC2E`, sans LR. Le texte de ce message étant en RAM, l'écran affiche « Check serial logs ». Le Flipper a donc redémarré deux fois au lieu d'une.
- **Refus radio :** `sillage_device_check.py --refusals` obtient 10 refus sur 10, dont 4 dans la marge. Le budget reste à 359/359 s et 35/35 s. C'est la réponse du Flipper : rien n'a été mesuré à la réception.
- **8 apps ouvertes puis fermées :** Bomberduck, Simon Says, NFC, 125 kHz RFID, Sub-GHz, iButton, Infrared et Momentum, sans redémarrage. La mémoire libre reste autour de 122 Ko. Après le dernier plantage, elle est à 116 Ko, cause non cherchée.
- **Écrans :** Radio Budget affiche `Refused 868.54: band edge` au-dessus du bouton OK, et l'écran de plantage tient comme prévu. Trois écrans d'accueil capturés sont corrects, dont Kelvin et Banc. Les autres animations et leur fluidité n'ont pas été vues.

**Pas encore vérifié sous `slg-007` :** la reconnexion Bluetooth, le choix `Default` après un redémarrage, le message de marge dans Sub-GHz, le budget après un vrai redémarrage, le message du chargeur, les tests unitaires, et l'enregistrement pour une HardFault, une BusFault, une UsageFault ou un débordement de pile. Un redémarrage qui ne passe pas par un plantage, comme celui du garde-fou de l'horloge HSE, n'enregistre rien.

## Vérifications de `slg-006`

`slg-006` reprend `slg-005` et ne change que les visuels : 4 animations d'accueil ajoutées (Ronds, Écoute, Bouée, Abysse) et 5 améliorées. Le code du firmware ne change pas, donc **le plantage au premier démarrage de `slg-005` n'est pas corrigé**.

- **Sur le Mac :** le paquet compile et contient les 9 animations, et l'audit passe. Les boucles n'ont pas de saut anormal, d'après l'écart entre images.
- **Sur un vrai Flipper :** ces animations ont été installées avec `slg-007`. La plupart et leur fluidité n'ont pas encore été vues.

## Vérifications de `slg-005`

`slg-005` reprend `slg-004` avec deux changements. Il tourne sur un vrai Flipper depuis le 3 novembre 2026, mais **son premier démarrage a planté, et la cause n'est pas trouvée**.

- **Marge aux bords de bande :** une porteuse à moins de 12,5 kHz d'un bord est refusée, avec son propre message à l'écran, dans le journal et dans Radio Budget. L'airtime d'une émission reste compté sur toute la bande.
- **Choix `Default` du pack :** il doit rester en place après un redémarrage, ce qui n'a pas encore été vu sur l'appareil.

**Sur le Mac :**
- **Tests du module radio :** 2275 contrôles, 0 échec, avec ASan et UBSan. Ils couvrent les limites exactes de la marge, les 69 canaux LPD433 et la liste de fréquences par défaut, avec l'arrondi de la puce. 13 bugs injectés exprès dans ce code : les 13 détectés, dont un par la compilation.
- **Audit statique :** tous les contrôles passent, dont deux nouveaux sur la marge.
- **`./fbt lint` et `./fbt lint_py` :** aucune erreur.
- **`./fbt fap_dist`, puis `./fbt updater_package` :** réussis, 210 pages de flash pour le firmware. Le paquet contient 227 apps et le pack Sillage, sans les ressources des tests unitaires. Lancées dans une même commande, ces deux étapes se sont gênées et ont échoué sur 3 copies vers `dist` : lance-les l'une après l'autre.

**Sous `slg-005`, sans rien émettre :**
- **Plantage au premier démarrage :** juste après l'installation, l'écran affichait « Flipper crashed and was rebooted » et « NULL pointer dereference ». L'appareil avait déjà redémarré seul. Ce texte est à une autre adresse dans `slg-004`, où il aurait donné un autre message : le plantage a donc eu lieu sous `slg-005`, avant le démarrage de 21:54:10. Aucun journal n'existe hors du port série UART, donc on ne sait pas quel code a planté. Le chemin du premier démarrage et la reconnexion Bluetooth de l'app Mac sont des pistes, sans preuve. Entre `slg-004` et `slg-005`, le firmware ne change que le contrôle d'émission, des textes et le menu du pack, et aucun appel de ce code n'a été trouvé au démarrage. Un bug plus ancien et intermittent est donc probable, là aussi sans preuve.
- **Après ce plantage :** un redémarrage normal n'a pas ramené le message. Ce n'est qu'un seul essai, et rien ne dit que le plantage ne reviendra pas.
- **Installation :** elle a pris environ 4 min 40. La version, l'API 88.5 et la région EU sont correctes. La sauvegarde de `/int` a réussi cette fois, et ses 11 fichiers ont gardé leur taille après l'installation.
- **Refus radio :** `sillage_device_check.py --refusals` obtient 10 refus sur 10, dont 4 dans la marge. C'est la réponse du Flipper : rien n'a été mesuré à la réception.
- **8 apps ouvertes puis fermées :** Bomberduck, Simon Says, NFC, 125 kHz RFID, Sub-GHz, iButton, Infrared et Momentum. Pas de redémarrage, et la mémoire libre reste stable autour de 120,6 Ko.
- **Visuels :** l'animation Kelvin s'affiche comme prévu. Radio Budget affiche « Refused 868.54 MHz: too close to band edge », mais **le bouton OK recouvre les mots « band edge »**. C'est corrigé dans `slg-007`.

**Pas encore vérifié sous `slg-005` :** la reconnexion Bluetooth, le choix `Default` après un redémarrage, le message de marge dans Sub-GHz, le budget après un vrai redémarrage, le message du chargeur, et les tests unitaires listés sous `slg-003`.

## Vérifications de `slg-004`

`slg-004` reprend `slg-003` et corrige la sortie de Bomberduck et de Simon Says. Il a tourné sur un vrai Flipper le 3 novembre 2026, avant `slg-005`. Son écran était normal 21 min après le démarrage, et aucun écran de plantage n'a été vu après l'installation.

**Sous `slg-004`, sans rien émettre :**
- **Installation :** elle a pris environ 3 min 20. La version, l'API 88.5 et la région EU sont correctes, et les 11 fichiers de `/int` ont gardé leur taille, clés Bluetooth comprises. La sauvegarde de `/int` prévue juste avant a échoué à cause d'un bug du script : seule la taille des fichiers a pu être comparée.
- **10 apps ouvertes puis fermées :** Bomberduck, Simon Says, Quadrastic, Doom, NFC, 125 kHz RFID, Sub-GHz, iButton, Infrared et Momentum. Pas de redémarrage, et la mémoire reste stable.
- **Visuels :** l'animation Temps et le Passeport s'affichent comme prévu sur le vrai écran. Les autres visuels n'ont pas été regardés.
- **Réglages sans pack :** ils passent au pack Sillage, parce qu'une valeur vide n'est pas relue. Pour la même raison, choisir `Default` dans le menu était perdu au redémarrage. C'est corrigé dans `slg-005`, sans test sur l'appareil pour l'instant.

- **Refus radio :** `sillage_device_check.py --refusals` obtient 6 refus sur 6, à 315 et 915 MHz et juste hors des quatre bords de bande. Le terminal affiche seulement le refus, sans annoncer d'émission avant.
- **Bluetooth :** une session s'est rouverte après l'installation, sans que l'appareil connecté ait été identifié.

**Pas encore vérifié sous `slg-004` :** le message du chargeur, le budget après un vrai redémarrage, et les tests unitaires listés sous `slg-003`.

**Sous `slg-002`, avant l'installation :** les apps sont celles de `slg-002`, sauf les deux versions corrigées, envoyées à part.

**70 apps qui n'émettent pas, ouvertes puis fermées par le port série :**
- **68 apps :** elles s'ouvrent et se ferment, sans redémarrage ni perte de plus de 512 octets de mémoire. Ce test ne les utilise pas : il vérifie seulement qu'elles se chargent et se quittent.
- **Bomberduck et Simon Says :** leur sortie par appui long sur Retour gardait un verrou que l'écran attend, ce qui peut bloquer toute l'interface. Sur Bomberduck, l'app restait ouverte, l'écran ne répondait plus, puis le port série non plus. Le Flipper a ensuite redémarré, sans qu'on sache si c'était automatique ou à la main. Corrigées, les deux apps se ferment 5 fois sur 5. L'ancienne version de Simon Says n'a pas été lancée : elle a le même défaut dans son code. Bomberduck vide aussi sa file d'événements après avoir retiré son affichage, et non plus avant.
- **Quadrastic :** pas de bug. Le moteur de jeu lit les touches une fois par image, donc un appui et un relâchement simulés ensemble sont perdus. Un appui espacé de 200 ms la ferme.
- **Premier passage :** 4inrow et Arkanoid se sont fermées d'elles-mêmes, Arkanoid a perdu 2400 octets et Asteroids a été refusée parce que Passeport était ouvert. Rien de cela ne s'est reproduit au passage suivant. Le script n'envoyait aucune touche à ce moment-là, et la cause n'est pas établie.

**Une recherche dans le code de `applications/external` :** elle cherche les sorties avec un verrou encore pris, et ne trouve que ces deux apps. Elle reste approximative. Elle signale aussi 23 apps qui vident leur file d'événements avant de retirer leur affichage, à relire une par une. La fenêtre est très courte et aucune n'a été corrigée, sauf Bomberduck.

**Deux vraies émissions, par erreur :** `sillage_device_check.py --refusals` demandait 434 790 001 Hz et 868 550 001 Hz en attendant un refus. Le CC1101 arrondit vers le bas par pas de 397 Hz et se cale sur 434 789 855 Hz et 868 549 804 Hz, dans les bandes. Le contrôle a donc accepté, et le Flipper a émis un code de test une fois sur chaque fréquence, soit environ 50 ms par émission d'après le calcul, sans mesure. Le script utilise maintenant des fréquences qui restent hors bande après l'arrondi, le vérifie avant d'envoyer et s'arrête au premier refus manquant. Cette version a ensuite obtenu tous ses refus sous `slg-004`.

**Limite découverte :** dans `slg-004`, le contrôle porte sur la fréquence de la porteuse, sans marge aux bords. Une porteuse à 145 Hz du bord reste acceptée, alors que le signal modulé et la tolérance du quartz peuvent déborder de la bande. `slg-005` ajoute une marge.

## Vérifications de `slg-003`

`slg-003` ajoute 14 correctifs d'Unleashed, dont 4 viennent aussi de l'officiel, le budget radio qui survit au redémarrage, les protections listées plus haut et l'identité visuelle. Il n'a pas été installé tel quel : ce qui a tourné sur l'appareil est noté sous `slg-004`.

**Sur le Mac :**
- **Tests du module radio :** 2164 contrôles, 0 échec, avec ASan et UBSan. 21 nouveaux contrôles couvrent le budget sauvegardé. 5 bugs injectés exprès dans ce code : les 5 détectés, après avoir renforcé le test des registres vides qui en laissait passer un.
- **Audit statique :** tous les contrôles passent.
- **`./fbt fap_dist` et `./fbt updater_package` :** réussis, 210 pages de flash utilisées pour le firmware.
- **`./fbt lint` et `./fbt lint_py` :** aucune erreur.
- **Visuels :** le script donne des fichiers identiques d'une exécution à l'autre, et les 25 icônes ont les dimensions attendues. Ils n'ont été regardés que sur des aperçus, pas sur l'écran.

**À vérifier sur l'appareil :**
- les 4 échecs de la suite `subghz` : le correctif d'Unleashed doit les corriger, mais `TEST_RANDOM_COUNT_PARSE` reste à 328 tant qu'il n'est pas mesuré
- la fuite de 2376 octets de la suite `rpc`, dont l'origine n'est toujours pas trouvée
- le budget après un vrai redémarrage. La suite `subghz` épuise le budget à 868 MHz, qui reste donc épuisé jusqu'à une heure après elle, même une fois le firmware normal réinstallé. Mesurer la coupure demande une bande inutilisée depuis une heure
- la suite `bt` : sauvegarde d'abord `/int/.bt.keys`, le correctif n'ayant jamais tourné
- les visuels à l'écran, en particulier les zones où l'écran écrit par-dessus une icône
- ce qui restait déjà à faire pour `slg-002`, listé ci-dessous

**Limite connue :** les correctifs repris ont été choisis un par un. D'autres commits d'Unleashed restent à examiner, notamment `1804b3982` (mémoire Sub-GHz), `b73694423` (liste des apps du chargeur), `a23fea874` (navigateur de fichiers) et `ad3d55bac`, `3fb1d5172` (FeliCa).

## Vérifications de `slg-002`

`slg-002` remplace `slg-001`. Les tests unitaires sur un vrai Flipper ont montré que le décodage Indala 224 échouait sur un contenu entièrement à zéro. Le correctif vient d'Unleashed (`76bddb682`, #4343). Aucune vraie carte Indala n'a été lue.

**Sur le Mac :**
- **Tests du module radio :** 2143 contrôles, 0 échec, avec les sanitizers ASan et UBSan. 8 bugs injectés exprès : 8 détectés.
- **Audit statique :** tous les contrôles passent. 17 régressions injectées exprès : toutes détectées, après avoir renforcé le contrôle du CLI qui en laissait passer une.
- **`./fbt fap_dist` depuis zéro :** 270 apps et 123 plugins compilent, sans symbole non résolu. Le paquet en contient 227 : il laisse de côté les 24 apps de débogage et les 19 exemples.
- **`./fbt updater_package` :** réussi, 180 Ko de flash libre.
- **`./fbt lint` :** aucune erreur.
- **`./fbt FIRMWARE_APP_SET=unit_tests updater_package` :** réussi, 29 suites de tests compilées.

**Tests unitaires sur un Flipper :** 28 suites sur 29 passent.
- **Coupure à 868 MHz :** un signal sans fin, antenne isolée, a été coupé après 35,555 s et 35,556 s sur deux passages, pour un budget de 35,5 s et une limite légale de 36 s.
- **Échecs, suite `subghz` :** 4 tests sur 88 échouent.
  - encodeurs Marantec24, Revers_RB2 et Legrand
  - `subghz_random_test`, qui compte 327 paquets au lieu de 328

  Le code de ces protocoles est identique à celui de Momentum, mais ces tests n'ont pas été lancés sur Momentum. La cause reste à trouver.
- **Fuite mémoire, suite `rpc` :** la suite passe, mais perd 2376 octets à chaque passage. L'origine n'est pas trouvée, et `rpc_app.c` diffère de Momentum.

**Sur le firmware installé, sans rien émettre :**
- **Identité :** version `slg-002`, sans modification locale, origine Sillage, API 88.5, région UE, radio active, pile radio 1.20.
- **Refus :** `subghz tx` refuse 315 MHz, 433,049999 MHz, 868,8 MHz et 915 MHz.
- **Réception :** `subghz rx` écoute à 315 MHz.
- **Apps ouvertes et fermées :** Sub-GHz, NFC, RFID 125 kHz, Infrarouge, iButton, GPIO, MFKey, NFC Magic, Momentum, Passeport et Bad KB. Ouvrir une app ne prouve pas que ses fonctions marchent.
- **Défaut connu :** `subghz tx` affiche `Transmitting at…` avant d'afficher le refus. Aucun signal ne part : `furi_hal_subghz_start_async_tx()` refuse avant d'activer l'émission.
- **Apps sur la carte :** les 227 FAP du paquet sont présentes, plus 5 FAP installées avant le flash. Le plugin Bambu est là, et les fichiers des tests unitaires sont partis.
- **Données, comparées à la sauvegarde sur 1244 fichiers :**
  - 1076 sont identiques.
  - 116 ont été remplacés par le paquet. Sauf `Manifest`, aucun n'avait été modifié par l'utilisateur.
  - 30 fichiers de l'ancien firmware sont absents. Une partie a changé de nom ou de dossier, comme les démos BadUSB et les scripts JS.
  - 18 assets NFC et MFKey ont changé, ce qui correspond à leur extraction à l'ouverture des apps.
  - `.dolphin.state` a changé, mais le compteur d'expérience reste à 2021.
  - `.bt.keys` a changé : voir ci-dessous.

**Problèmes trouvés sur l'appareil :**
- **Appairages Bluetooth effacés, puis restaurés :** `.bt.keys` est passé de 448 à 44 octets. La cause probable est la suite `bt` des tests unitaires. `bt_test_delete_generates_new_keys_and_not_legacy` appelle `bt_keys_storage_delete()`, qui efface la vraie base d'appairage de la puce, même quand le test vise son propre fichier. Ce test vient de l'officiel (`0d5beedb0`, #4240). La cause n'est pas confirmée : `storage timestamp` renvoie la même heure pour tous les fichiers. Le fichier a été restauré depuis la sauvegarde, et les clés racines n'avaient pas changé. Après redémarrage, il reste identique à la sauvegarde et le Bluetooth répond. L'app Flipper du Mac a ensuite créé un nouvel appairage avec code, puis ouvert sa session RPC. Cet appairage s'est écrit après les 404 octets déjà présents, ce qui montre que la puce a rechargé les anciens. La reconnexion d'un ancien appareil n'a pas été testée. Un premier échec de connexion venait du Bluetooth du Mac, qui était désactivé.
- **Port série et menu bloqués :** les 5 FAP installées avant le flash sont compilées pour l'API 87, et Sillage est en API 88. À leur ouverture, le service `loader` attend une réponse sur l'écran `App Too Old` (code de Momentum). Tant qu'il n'y a pas de réponse, `loader open` et le menu restent bloqués. C'est l'explication la plus probable du blocage, que seul `Gauche + Retour`, câble USB débranché, a levé. L'utilisateur a confirmé cet écran sur son appareil, mais le blocage n'a pas été reproduit tel quel.
- **Ces 5 FAP, ouvertes une par une avec une réponse sur l'appareil :** `wave`, `morse_master`, `moon_phases` et `nfc_dict_manager` démarrent, tournent 6 s et se ferment, sans redémarrage. `digital_kaleidoscope` démarre aussi, sans redémarrage, mais l'USB s'est déconnecté une fois pendant son ouverture, et elle n'était plus ouverte après 6 s au second essai. La cause de ces deux points n'est pas connue. Seul le démarrage a été testé, pas leurs fonctions.
- **Mémoire libre :** sans app ouverte, elle est passée de 133 Ko à 108 Ko entre les deux séries d'essais. La cause n'est pas connue. Après redémarrage, avec l'app Flipper connectée en Bluetooth, elle est de 94 Ko.

**Pas encore fait :**
- émission autorisée à 433,92 MHz, refus d'un code tournant et refus sur CC1101 externe
- lectures NFC et RFID avec de vraies cartes, transferts par Bluetooth, BadUSB, U2F, Asset Packs et `mtp`
- écrans du budget radio, du Passeport et des refus, vérifiés à l'œil
- puissance rayonnée, faute d'appareil de mesure

**Attention :** ne lance pas la suite `bt` sur un Flipper dont tu veux garder les appairages Bluetooth. Lance les suites une par une, sans `bt`, ou sauvegarde `/int/.bt.keys` avant.

**Firmware de test :** il ne compilait plus chez Momentum. Le runner a été corrigé et la suite JS est retirée (JS y est devenu une FAP). Le lancement automatique au démarrage de Momentum est retiré, car il consommait le budget radio et attendait des réponses à des boîtes de dialogue. Cinq tests de décodage restent désactivés : Solight TE44, Bresser 3CH v0 et v1, Vauno EN8822C et Acurite 592TXR.

**Tests adaptés à ce firmware :** une réussite de ces tests ne vaut donc pas preuve indépendante.
- le test des fréquences accepte le refus pour budget épuisé
- le renommage RPC d'un nom vide attend `ERROR_STORAGE_NOT_EXIST`
- le test de `DialogsFileBrowserOptions` attend 32 octets au lieu de 28
- le test infrarouge lit `projectors.ir`, avec les signaux Play et Pause
- `linear_delta3.sub` déclarait `Repeat: 10`, retiré dans `slg-003` avec le vrai correctif du décodeur

**Paquets :** `releases/slg-002/` contient ce firmware, le firmware de test et leurs empreintes dans `SHA256SUMS`. Le firmware de test ne sert qu'aux tests : ne le garde pas installé.

## Crédits

Le travail de fond revient à [Flipper Devices](https://github.com/flipperdevices/flipperzero-firmware), à [Next-Flip et aux contributeurs de Momentum](https://github.com/Next-Flip/Momentum-Firmware), à [DarkFlippers et aux contributeurs d'Unleashed](https://github.com/DarkFlippers/unleashed-firmware), à [RogueMaster](https://github.com/RogueMaster/flipperzero-firmware-wPlugins), et aux auteurs de chaque app, cités dans son dossier. L'historique git garde leur attribution. Le README d'origine est conservé dans [`documentation/ReadMe_Momentum.md`](documentation/ReadMe_Momentum.md).

## Maintenance

Momentum n'a plus de commit depuis août 2026. Chaque mise à jour de l'officiel ou d'Unleashed se fusionne à la main, depuis les remotes `ofw` et `unleashed`.

Compile ensuite avec `fap_dist` : NFC, RFID et Sub-GHz sont des FAP, donc `fw_dist` ne les compile pas.

```bash
./fbt fap_dist
```

Ces deux commandes signalent ensuite ce qu'une fusion aurait pu rétablir :

```bash
bash scripts/sillage_host_tests.sh
```

```bash
python3 scripts/sillage_audit.py
```

Si le dépôt devient public, relis d'abord le point sur le marquage CE dans `documentation/CONFORMITE_UE.md` et tes obligations GPL : il faut fournir le code source correspondant à tout binaire distribué.
