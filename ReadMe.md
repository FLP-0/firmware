# Sillage

![Sillage](documentation/da/banner.png)

Un firmware pour Flipper Zero, basé sur Momentum, avec une émission radio limitée aux règles européennes directement dans le noyau.

**État :** `slg-008` tourne sur un vrai Flipper. Sur son code, 28 suites de tests unitaires sur 29 passent, et la suite Bluetooth n'a volontairement pas tourné. `slg-005` a planté à son premier démarrage, pour une cause encore inconnue, et ça ne s'est pas reproduit depuis. Aucun signal autorisé n'a encore été vérifié à la réception. Ce qui n'est pas vérifié est listé dans [`SILLAGE.md`](SILLAGE.md). Fais une sauvegarde avant de l'installer. Sillage n'est ni certifié, ni affilié à Flipper Devices ou à Momentum.

## Ce qu'il apporte

- **La base de Momentum :** interface, Asset Packs, gestion de fichiers et réglages. Ta carte SD reste compatible.
- **L'officiel 1.5.1 :** API 88 et correctifs NFC et stockage.
- **Le meilleur d'Unleashed :** MIFARE Plus SL3, Ultralight AES, Hitag micro, effacement des T5577, saisie RFID par code site et numéro, ainsi que de nombreux correctifs de fiabilité.
- **Un temps d'émission contrôlé :** aucun des firmwares étudiés ne le limite. Sillage suit le temps restant par bande et coupe un signal en cours quand le budget est épuisé.
- **Des refus expliqués :** Sub-GHz indique pourquoi il refuse d'émettre et combien de temps attendre.
- **Un journal d'émission optionnel :** pour documenter un audit de ton propre matériel.
- **Un Passeport utile :** budget radio en direct et état du firmware, d'un clic droit depuis l'accueil.
- **Un journal des plantages :** sur la carte SD, avec l'adresse du code en cause.
- **Sa propre identité visuelle :** logo et 12 animations, à cadence lente pour rester lisibles sur le LCD.

La réception reste entière sur toute la plage du CC1101. L'émission est limitée à 433,05–434,79 MHz et 868,15–868,55 MHz, à 12,5 kHz au moins des bords depuis `slg-005`, sur la radio interne, et sans codes tournants. 40 apps offensives ou impossibles à contrôler ont été retirées. MFKey et NFC Magic restent, pour tes propres cartes.

## Documents

- [`SILLAGE.md`](SILLAGE.md) : sources, ce qui a été ajouté, retiré ou laissé de côté, et crédits
- [`documentation/CONFORMITE_UE.md`](documentation/CONFORMITE_UE.md) : ce que le verrou applique, et ce qu'il ne garantit pas
- [`CHANGELOG.md`](CHANGELOG.md) : historique de Momentum
- [`documentation/ReadMe_Momentum.md`](documentation/ReadMe_Momentum.md) : README d'origine de Momentum

## Compiler et installer

```bash
git submodule update --init --recursive
```

```bash
./fbt updater_package
```

Le paquet est créé dans `dist/f7-C/`. Installe le fichier `.tgz` avec qFlipper, par « Install from file ». Pour revenir au firmware officiel, utilise le bouton d'installation de qFlipper.

## Vérifier

Ces tests ne demandent pas de Flipper :

```bash
bash scripts/sillage_host_tests.sh
```

```bash
python3 scripts/sillage_audit.py
```

Celui-ci vérifie les animations contre la charte, et demande Pillow :

```bash
python3 scripts/sillage_art_check.py
```

Sur l'appareil, les tests unitaires se compilent avec :

```bash
./fbt FIRMWARE_APP_SET=unit_tests updater_package
```

## Licence

GPL-3.0, sans garantie, comme les projets d'origine. Sillage est une version modifiée de Momentum : le détail des modifications est dans `SILLAGE.md`.
