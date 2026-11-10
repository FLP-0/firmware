# Sillage et les règles radio européennes

Ce document décrit ce que le firmware applique, sur quels textes, et ce qu'il ne garantit pas. Ce n'est pas un avis juridique, et **Sillage n'est pas certifié**.

## Ce qui est appliqué

La référence est l'annexe de la décision 2006/771/CE, remplacée par la [décision d'exécution (UE) 2025/105](https://eur-lex.europa.eu/eli/dec_impl/2025/105/oj/eng) du 22 janvier 2025. Une seule recherche a été faite pour une modification plus récente, sans résultat : à revérifier avant toute distribution.

| Bande de la décision | Plage légale | Puissance légale | Temps d'émission légal | Ce que Sillage applique |
|---|---|---|---|---|
| 44b | 433,05–434,79 MHz | 10 mW e.r.p. | 10 % | Porteuse entre 433,0625 et 434,7775 MHz, 359,5 s par heure |
| 48 | 868–868,6 MHz | 25 mW e.r.p. | techniques d'accès au spectre, ou 1 % | Porteuse entre 868,1625 et 868,5375 MHz, 35,5 s par heure |

- **Temps d'émission :** l'annexe définit le temps d'émission sur « une période continue d'une heure », par bande. Sillage utilise une fenêtre glissante de 60 minutes par bande. Il compte tout le temps où la puce est en émission, y compris les niveaux bas d'un signal OOK : c'est plus strict que le texte.
- **Marge d'arrêt :** 0,5 s est retirée de chaque budget. Quand le budget est atteint, le noyau termine le signal, puis l'application coupe la radio à son prochain contrôle, toutes les 100 à 333 ms.
- **Bande 48 :** Sillage n'implémente pas de technique d'accès au spectre (écoute avant émission). Il applique donc la limite de 1 %.
- **Bords de bande :** depuis `slg-005`, la porteuse doit rester à 12,5 kHz au moins du bord de 433,05–434,79 MHz et de 868,15–868,55 MHz, soit la moitié d'un canal de 25 kHz. Cette marge est un choix de Sillage, pas une exigence du texte. Les 69 canaux LPD433 restent utilisables. À 868 MHz, la plage de départ est déjà plus étroite que le texte, comme dans la table UE d'origine.

## Où le contrôle a lieu

- **Fréquence :** le noyau relit la fréquence réellement réglée dans la puce à chaque passage en émission, quel que soit le code qui a écrit ses registres, et même si une émission est déjà ouverte. Avant le 10 novembre 2026, seul le premier passage était jugé.
- **Presets :** un preset, y compris celui d'un fichier de la carte SD, n'écrit que les registres de configuration de la puce. Les commandes qui la mettent en émission sont écartées, et le mode « émettre après un paquet reçu » devient « repos ». Avant cette date, un preset pouvait contourner le contrôle. Ce filtre vient de la lecture de la fiche technique du CC1101, et n'a pas encore été essayé sur un appareil.
- **Budget :** `furi_hal_subghz_tx()` et `furi_hal_subghz_start_async_tx()` refusent quand le budget est épuisé. Un signal asynchrone en cours est coupé à la fin du budget, même s'il est sans fin.
- **Puissance :** seules les valeurs de PATable des presets d'origine passent, y compris depuis un fichier sur la carte SD. Le réglage `TX Power` reste, car il ne peut que baisser la puissance.
- **Région :** la table UE s'applique sur tout appareil. Un fichier de région sur la carte SD est lu puis ignoré.
- **CC1101 externe :** réception seule, car l'antenne et l'amplificateur sont inconnus. Ses presets passent par le même filtre.
- **Codes tournants :** lecture et sauvegarde possibles, envoi refusé.
- **Réception :** inchangée sur toute la plage du CC1101.

## Ce que le firmware ne garantit pas

- **Puissance rayonnée :** la limite légale porte sur la puissance rayonnée (e.r.p.), pas sur le réglage de la puce. Sillage garde les réglages d'origine, mais la valeur réelle dépend de la carte et de l'antenne, et elle n'a pas été mesurée. Il faudrait un analyseur de spectre.
- **Largeur du signal :** la marge de 12,5 kHz réduit le risque de déborder d'une bande, sans le supprimer. Elle ne dépend pas du preset et ne couvre ni une FSK à forte déviation, jusqu'à ±47,6 kHz, ni la tolérance du quartz. Près d'un bord, préfère une fréquence plus centrale.
- **Marquage CE :** un firmware modifié peut sortir du cadre de la déclaration de conformité du fabricant, au titre de la directive 2014/53/UE. C'est aussi pour cette raison que le dépôt reste privé : distribuer un produit radio engage d'autres obligations.
- **Redémarrage :** le temps d'émission utilisé est recopié dans deux registres de l'horloge sauvegardée. Il survit à un redémarrage et à une mise à jour, et reste compté jusqu'à une heure après la dernière copie. Trois cas le perdent ou le raccourcissent : une réinitialisation d'usine, une batterie entièrement vide et une horloge avancée à la main. Si l'appareil plante en pleine émission, ce qui a suivi la dernière copie est perdu : les apps la déclenchent toutes les 100 à 333 ms en suivant leur signal.
- **Apps installées à la main :** le contrôle couvre le firmware et ses API. Une FAP qui pilote directement le bus SPI de la radio peut le contourner. Le pilote du CC1101 externe est lui-même un plugin chargé depuis la carte SD : remplacé par un autre, il échappe à la règle « réception seule ». De même, une app qui garde la puce en émission par `furi_hal_subghz_tx()` sans signal asynchrone n'est coupée que si elle interroge `furi_hal_subghz_tx_is_within_budget()`, ce que fait la commande `subghz tx_carrier` du CLI. Le budget reste compté dans tous les cas.
- **Rejeu RAW :** rejouer un enregistrement brut reste possible, dans les limites de fréquence et de temps d'émission. Le firmware ne peut pas savoir ce qu'il contient, et ne pas brouiller ni déclencher le matériel d'autrui reste de ta responsabilité.
- **Autres radios :** le contrôle porte sur le Sub-GHz. Le Bluetooth reste géré par la pile radio d'origine. Les modules externes sur GPIO (ESP32, nRF24) échappent à ce firmware : les apps d'attaque ont été retirées, mais rien n'empêche d'en installer.

## Le cadre français, en résumé

- **Code pénal, article 323-3-1 :** détenir ou céder un outil conçu pour porter atteinte à un système de données est puni, « sans motif légitime ». MFKey et NFC Magic restent présents pour tes propres cartes.
- **Code des postes et des communications électroniques :** l'article L.33-3-1 interdit les brouilleurs. L'article L.39-1 punit notamment leur usage, de six mois de prison et 30 000 € d'amende, selon l'ANFR.
- **Directive 2014/53/UE (RED) :** son article 3(3)(d, e, f) sur la cybersécurité s'applique depuis le 1er août 2025, et le règlement délégué 2026/339 le remplace à partir du 11 décembre 2027. Le règlement sur la cyberrésilience (CRA) s'applique pleinement à la même date. Une éventuelle exemption pour un projet open source non commercial n'a pas été vérifiée.

Ces points viennent de sources lues pendant le projet ([Légifrance](https://www.legifrance.gouv.fr/codes/id/LEGISCTA000006149839/2026-02-02), [ANFR](https://anfr.fr/en/controler/cadre-juridique)), sans contrôle par un juriste.

## Vérifier le verrou

```bash
bash scripts/sillage_host_tests.sh
```

```bash
python3 scripts/sillage_audit.py
```

Les tests unitaires sur l'appareil vérifient aussi les refus et coupent un vrai signal sans fin : voir `documentation/UnitTests.md`, puis la suite `subghz`. Le dernier test consomme le budget de 868 MHz, soit 35,5 s au maximum, avec le chemin d'antenne isolé. Ce budget reste épuisé jusqu'à une heure, même après un redémarrage.

**Mesuré sur un Flipper avec `slg-002` :** le signal a été coupé après 35,555 s et 35,556 s sur deux passages, sous la limite légale de 36 s. Cette durée vient de l'horloge du firmware, pas d'un appareil de mesure radio. Le CLI refuse aussi d'émettre à 315 MHz, 433,049999 MHz, 868,8 MHz et 915 MHz.

**Vu sur un Flipper avec `slg-004` :** `scripts/sillage_device_check.py --refusals` obtient 6 refus sur 6, à 315 et 915 MHz et juste hors des quatre bords de bande. 

**Vu sur un Flipper avec `slg-005`, puis `slg-007` :** le même script obtient chaque fois 10 refus sur 10, dont 4 dans la marge. C'est la réponse du Flipper : rien n'a été mesuré à la réception.

**Vu sur un Flipper avant `slg-008` :** les 868 MHz épuisés par les tests sont restés épuisés après une installation et plusieurs redémarrages. Le Passeport affichait `wait 42 min`, puis `wait 17 min`, comme attendu pour une fenêtre d'une heure.

L'émission autorisée n'a pas encore été testée à la réception.
