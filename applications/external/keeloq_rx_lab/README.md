# KeeLoq RX Lab

Application externe GPL-3.0-only de réception et d'analyse passive des enveloppes
HCS301, intégrée à Sillage. Le paquet normal `./fbt fap_dist` inclut sa FAP dans
`apps/Sub-GHz/`, sans ajout au noyau ni modification de l'API du firmware.

## Utilisation

- Haut/Bas choisissent `Capture`, `Analyze`, `Local demo` ou `About`. Les textes à l'écran sont
  en anglais, comme le reste de l'interface et comme le demande la charte de Sillage.
- Gauche/Droite dans le menu choisissent 315,00 / 433,92 / 868,35 MHz, en OOK650.
- `Capture` attend une enveloppe puis arrête la réception et affiche le résultat.
- `Analyze` affiche le dernier résultat, conservé uniquement en RAM.
- `Local demo` affiche des champs fictifs sans utiliser la radio.
- `About` comporte deux pages, accessibles avec Gauche/Droite.
- Retour arrête la capture et revient au menu ; Retour depuis le menu ferme l'app.

La radio utilisée est le CC1101 interne. La présence du périphérique se vérifie
avec `subghz_devices_is_connect()` : son interconnexion n'a pas de callback
`begin`, et `subghz_devices_begin()` renvoie donc `false` sur cette base Sillage.

## Format reconnu et limites

La clé KeeLoq fait 64 bits, mais le mot radio HCS301 fait **66 bits**, dont un bloc
opaque de 32 bits et 34 bits publics. Le cœur portable `core/hcs301_rx.c`
reconnaît le préambule, l'en-tête, les impulsions PWM et la garde finale. Il conserve
l'ordre LSB d'abord du fil et prend en charge les cadences nominales 100, 200 et
400 µs.

Un récepteur OOK allonge souvent les niveaux hauts et raccourcit les bas d'autant.
Le décodeur mesure ce décalage sur le préambule : la moyenne des hauts et celle des
bas y valent chacune un Te tel que ce récepteur le rend, et Te est leur moyenne.
Chaque intervalle est ensuite comparé à ces valeurs, à 30 % de sa durée nominale
près. Le décalage accepté va jusqu'à 40 % de Te, soit 160 µs à 400 µs et 80 µs à
200 µs, dans un sens comme dans l'autre.

L'écran affiche le numéro de série, le bouton, les indicateurs batterie/répétition
et le bloc opaque. Il ne déchiffre pas ce bloc et indique `Counter: unknown`.
Une enveloppe au bon format n'est pas authentifiée ; le format ne fournit pas de
CRC d'enveloppe. Les variantes d'autres composants KeeLoq, les préambules modifiés,
la FSK et les formats de fichier limités à 64 bits ne sont pas pris en charge.

Référence du format : [Microchip HCS301 DS21143C, §4, figures 9-4/9-5 et table
9-4](https://ww1.microchip.com/downloads/en/devicedoc/21143c.pdf).

## Arrêt et gestion des erreurs

Le callback radio copie seulement une impulsion dans une file de taille bornée,
sans attente ni allocation. L'analyse et les appels radio se font dans le thread
de l'application ; le dessin lit une copie du modèle protégée par mutex. Une touche
ne change que le modèle sous ce mutex : la radio est démarrée ou arrêtée une fois
le mutex rendu, pour que le dessin n'attende jamais le bus SPI.

Quand la file est pleine, l'ISR abandonne l'intervalle et compte la perte. Le
prochain intervalle mis en file porte ce compte : le décodeur repart de zéro à cet
endroit, si bien qu'aucune trame ne peut enjamber un trou. La réception continue,
et l'écran de capture affiche le nombre d'intervalles perdus. OK relance la capture
avec une file, un décodeur et un compteur remis à zéro. La fermeture retire le
view port avant de libérer les files et le mutex, puis libère la mémoire.

Les pages d'information indiquent réception uniquement, aucune ouverture et aucun
démarrage. Elles signalent les risques de désynchronisation, désappairage et
blacklist lors de tentatives de rejeu, d'après la [FAQ
Unleashed](https://github.com/DarkFlippers/unleashed-firmware/blob/102097394f1e97f39c16c4cec5e18be04696450b/documentation/FAQ.md#can-i-clone-a-car-key-fob-for-my-own-car-to-use-my-flipper-as-a-key).
Cette app n'implémente ni rejeu, ni prédiction, ni émission.

## Métadonnées

`data/` contient un schéma JSON marque → plage d'années → champ de clé 64 bits,
avec statut de vérification, source et notes. Les deux exemples sont fictifs,
explicitement signalés ; leurs clés sont absentes (`null`). Aucune clé réelle
n'est incluse. Ces fichiers sont documentaires, non chargés ni embarqués par l'app.
Une plage d'années doit aussi respecter `from <= to`, et les identifiants doivent
être uniques. Une marque et une année ne suffisent pas à établir une compatibilité.

## Compilation et vérifications

Depuis la racine de Sillage :

```sh
./fbt fap_keeloq_rx_lab
sh scripts/sillage_host_tests.sh
python3 scripts/sillage_audit.py
```

Les tests sont dans `scripts/tests/keeloq_rx_lab/`, en dehors des sources FAP.
Ils couvrent 84 enveloppes synthétiques, les cadences et bits d'état, un décalage
haut/bas de -40 % à +40 % de Te (et son rejet au-delà), les trames incomplètes,
les timings invalides, la récupération après erreur, un bit surnuméraire et
200 000 intervalles de bruit, avec ASan et UBSan. Les vérifications n'utilisent pas
`assert()` : elles restent actives avec `-DNDEBUG`, et le test échoue si le nombre
d'enveloppes décodées n'est pas celui attendu.

Vérification locale du 6 novembre 2026, sur la base Sillage `0ddc7658086a` :
compilation ARM de la FAP, validation des imports pour l'API 88.6, tests natifs du
décodeur, 2 275 contrôles radio existants et audit Sillage réussis. La CI dédiée
recompile la FAP et relance les tests quand ces sources changent.

**Sur un vrai Flipper, le 6 novembre 2026 :**
- **Installation :** paquet complet du commit `7aa2d518` (version `slg-dev`), installé
  en environ 3 min 40 après une sauvegarde de `/int` comparée au md5. La version,
  l'API 88.6 et la région EU sont correctes, et les 11 fichiers de `/int` ont gardé
  leur taille.
- **FAP :** celle de l'appareil a la même empreinte md5 que celle compilée.
- **Ouverture et fermeture :** l'app s'ouvre sur son menu, vu dans le flux d'écran,
  et Retour la ferme. La mémoire libre revient à 264 octets près. Aucun nouveau
  plantage n'est enregistré.
- **Radio :** elle n'a pas été démarrée.

**Pas encore vérifié sur matériel :** réception RF avec une vraie télécommande, les
écrans autres que le menu, la netteté sur le LCD, consommation, charge de l'ISR et
débordements en conditions réelles. Ces vérifications restent nécessaires avant de
qualifier l'application de stable sur un appareil.

Code préparé avec OpenAI Codex à la demande du propriétaire du fork privé.
Licence : [GPL version 3](../../../LICENSE), identifiant SPDX `GPL-3.0-only`.
