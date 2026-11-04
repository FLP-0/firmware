# Plan de `slg-008`

Écrit la nuit du 3 au 4 novembre 2026, et exécuté sans validation intermédiaire : l'utilisateur dormait et a approuvé d'avance ce qui est proposé ici. Ce plan est exécuté : les résultats et ce qui reste à vérifier sont dans [`SILLAGE.md`](../SILLAGE.md).

**Écarts :**
- L'animation du chargeur n'a pas été portée, car le menu de Momentum l'affiche déjà.
- Revers RB2, le test aléatoire Sub-GHz et le choix `Default` depuis l'écran Graphics ont été corrigés en plus. Ces trois points sont apparus pendant les tests.

## Limites gardées

- Rien n'est envoyé à Momentum, et le dépôt reste privé.
- Aucune émission radio de ma part : seulement des refus, de la réception et les tests sur chemin isolé.
- Rien n'est supprimé sur l'appareil. Sauvegarde vérifiée au md5 avant chaque installation. La suite `bt` ne tourne pas.
- Une fonction qu'on ne peut pas essayer ici n'est pas présentée comme vérifiée.

## Ce qu'a montré l'état des lieux

- **Cadence :** 34 animations officielles sur 35 tournent à 2 images/s, et la dernière à 1. Celles de Sillage tournent à 6–8 images/s. Sur un LCD lent, c'est probablement la cause principale de leur rendu flou. Cette cause n'a pas été mesurée : aucun instrument ici ne voit le vrai écran.
- **Mouvements :** de nombreux pixels isolés changent à chaque image : le bruit de `Ecoute`, les trames de `Banc` et le plancton de `Abysse`. `Phare` tourne comme une hélice.
- **Passeport :** la seconde page n'est signalée nulle part, et le budget radio s'y lit en texte brut.
- **Logo de démarrage :** petit, avec un sillage en pointillés.
- **Sources :** la recherche web n'a presque rien apporté. Les journaux git de l'officiel et d'Unleashed sont la vraie source. Plusieurs candidats sont déjà dans Sillage.

## Travaux

### Animations

Les neuf sont redessinées selon des règles communes, à ajouter à la charte :

- 4 images/s
- silhouettes pleines
- trame fixe à l'écran, jamais en mouvement
- rien d'important dans les 13 lignes du haut, couvertes par la barre d'état
- boucle sans saut

### Logo et Passeport

- **Logo :** logotype plus grand au démarrage, écran de mise à jour retravaillé.
- **Passeport :**
  - carte redessinée, avec indication des pages
  - jauges de chevrons pour le budget radio, avec mise à jour en direct
  - nouvelle page d'informations : version, API, temps depuis le démarrage, dernier plantage

### Fonctions

- **Journal des plantages sur la carte SD :** écrit à la fermeture de l'écran de plantage.
- **Chargeur :** animation pendant la lecture d'une FAP, et retour direct à la liste des apps (Unleashed).
- **NFC :** émulation FeliCa et ses correctifs (officiel), arrêt du dictionnaire MIFARE une fois la carte lue (Unleashed).
- **Petits correctifs :** coquilles (officiel) et interface (Unleashed).

### Laissé de côté, sauf s'il reste du temps

- **Trop gros ou impossibles à tester sans matériel :** application T5577 (58 fichiers), Type 4 NFC (32 conflits), mémoire Sub-GHz (13 conflits), doublons en lecture Sub-GHz, EM4100 sur ID8268.
- **Hors périmètre :** paramètres d'identité BadUSB, Sniff Password et dictionnaires T5577.

## Vérification

1. Sur le Mac : `sillage_host_tests.sh`, `sillage_audit.py`, `fbt format`, `lint`, `lint_py`, `fap_dist`, puis `updater_package`.
2. Sur le Flipper, avec le firmware de test : toutes les suites sauf `bt`.
3. Sur le Flipper, avec `slg-008` :
   - version et API
   - fichiers de `/int` inchangés
   - 10 refus radio
   - ouverture et fermeture d'apps
   - vraies captures de chaque animation et de chaque page du Passeport
   - un plantage volontaire pour vérifier le journal
