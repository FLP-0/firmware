# Direction artistique de Sillage

![Sillage](da/banner.png)

## L'idée

Un sillage est ce qu'un passage laisse derrière lui, et il s'efface. Sillage fait la même chose avec la radio : ce que le Flipper émet est compté, reste en mémoire une heure, puis disparaît.

Tout le visuel vient de là : une ligne qui s'ouvre et s'efface.

## Le motif

**La pente 1:3.** Un sillage s'ouvre d'environ 19,5°, quelle que soit la vitesse : c'est l'angle de Kelvin. Sur une grille de pixels, cela donne un pixel de côté pour trois de long. Toutes les diagonales de l'identité suivent cette pente : le sillage, le logo et le cisaillement du nom.

**La trame qui s'efface.** L'écran n'a pas de gris. Une trame de Bayer 4×4 en tient lieu, et elle a un sens : ce qui est tramé est de l'eau, ou quelque chose qui s'efface avec le temps. Elle ne sert pas de décor.

**L'aileron.** C'est la seule figure récurrente. Il n'a ni visage, ni nom, ni expression. Quand un écran doit dire une humeur, c'est la mer qui change : calme et soleil, houle, pluie. Le Passeport le montre bien.

## Le nom et le logo

| | |
|---|---|
| ![Nom](da/wordmark.png) | **Le nom.** Capitales cisaillées à 1:3. Le A n'a pas de barre : c'est le chevron du sillage vu de la proue. |
| ![Logo](da/mark_32.png) | **Le logo.** L'aileron à la pointe de son sillage, en 32 et 16 pixels. |

- Sous 10 pixels de haut, le nom passe en petites lettres droites, sans cisaillement : le biais les rendrait illisibles.
- Le logo ne se déforme pas, ne se retourne pas et ne reçoit ni contour ni ombre. L'aileron avance toujours vers la droite.
- Le dauphin de Flipper, ses personnages et ceux d'autres œuvres n'entrent pas dans cette identité.

## L'écran

L'écran fait 128×64 pixels, en noir sur un rétroéclairage orange. Il n'y a pas d'autre couleur.

- **Angles :** toujours coupés, jamais droits. Le cadre double de `frame2()` sert aux cartes et aux cadres.
- **Polices :** celles du firmware, `helvB08` pour les titres et `haxrcorp4089` pour le reste. Le pack ne les remplace pas, pour que rien ne perde en lisibilité. Les diapositives les réutilisent lettre pour lettre.
- **Langue :** l'anglais à l'écran, comme le reste de l'interface. Le français dans la documentation.
- **Icônes :** chacune garde les dimensions de celle qu'elle remplace et laisse libre la zone où l'écran écrit son texte.
- **La jauge :** une rangée de chevrons indique le temps d'émission. Ceux qui sont passés deviennent pointillés.

## Le ton

Court et factuel. Un message dit ce qui se passe, pourquoi, et quand cela se débloque.

| À l'écran | Pourquoi |
|---|---|
| `Outside EU bands` | La cause, sans reproche |
| `Too close to band edge` | Une cause précise : la fréquence est dans la bande |
| `Airtime used up` | Les mots de la réglementation, simplifiés |
| `Rolling code: receive only` | Ce qui reste possible |

Pas de blague de pirate, de tête de mort, d'argot ou d'emoji. Sillage est un outil d'audit de son propre matériel, et son visuel le dit. La documentation tutoie et reste en français.

## Les animations

| | |
|---|---|
| ![Kelvin](da/Sillage_Kelvin_128x64.gif) | **Kelvin.** L'aileron traverse l'écran. Son sillage reste là où il a coupé l'eau, s'ouvre et s'amincit. |
| ![Houle](da/Sillage_Houle_128x64.gif) | **Houle.** Trois plans de vagues sous un croissant de lune. L'aileron suit la vague du milieu, et la lune trace un chemin sur l'eau. |
| ![Phare](da/Sillage_Phare_128x64.gif) | **Phare.** Vu de côté, le faisceau raccourcit, éclate vers nous, puis passe de l'autre côté. Fond noir. |
| ![Temps](da/Sillage_Temps_128x64.gif) | **Temps.** Un mât émet et la jauge descend. Une fois vide, le silence, jusqu'à ce qu'elle se remplisse. C'est le budget radio. |
| ![Banc](da/Sillage_Banc_128x64.gif) | **Banc.** Sous la surface, un banc traverse, les algues se balancent et des bulles montent. |
| ![Ronds](da/Sillage_Ronds_128x64.gif) | **Ronds.** Deux gouttes tombent sur un étang. Leurs ronds se croisent, puis l'eau redevient calme. |
| ![Écoute](da/Sillage_Ecoute_128x64.gif) | **Écoute.** Un spectre et sa cascade, avec trois signaux nets et rien d'autre : la réception, toujours permise. |
| ![Bouée](da/Sillage_Bouee_128x64.gif) | **Bouée.** À l'aube, une bouée oscille et clignote, une mouette passe. |
| ![Abysse](da/Sillage_Abysse_128x64.gif) | **Abysse.** Un aileron passe dans le noir. Le plancton qu'il réveille dessine son sillage, puis s'éteint point par point. Fond noir. |
| ![Grain](da/Sillage_Grain_128x64.gif) | **Grain.** Un nuage traverse avec son rideau de pluie. La houle grossit dessous, l'aileron tient, puis la mer se calme. |
| ![Marée](da/Sillage_Maree_128x64.gif) | **Marée.** L'eau monte et descend le long d'une échelle de marée. La lune y pose son reflet, et le sable mouillé sèche derrière elle. |
| ![Régate](da/Sillage_Regate_128x64.gif) | **Régate.** Des voiles tiennent leur bord au loin. Plus près, d'autres passent et gîtent dans les risées, chacune sur son sillage. |

Les règles :

- 4 images par seconde, 32 à 54 images. Le LCD est lent : l'officiel tourne à 2 images par seconde. Ce choix vient de cette comparaison, il n'a pas été mesuré sur l'écran.
- Des silhouettes pleines, plutôt que des pixels isolés qui bougent.
- La trame reste fixe à l'écran. Seuls ses bords bougent.
- Rien d'important dans les 13 lignes du haut : la barre d'état les couvre.
- Une boucle sans saut : chaque plan fait un nombre entier de cycles.
- Deux écrans seulement à fond noir : Phare et Abysse.
- Une seule idée par animation, sans texte ni bulle.

La pluie du Grain suit la règle de la trame : ses traits ne bougent pas, c'est le rideau qui glisse dessus. Son nuage tient entier sous la barre d'état.

Le Grain ne sort que si la mer du Passeport n'est plus calme, donc à partir d'une humeur de 5 : il sort alors deux fois plus souvent que les autres. Les onze autres sortent par tous les temps. Cette table est dans `scripts/sillage_art.py`, et le réglage `Unlock Anims` de Momentum l'ignore.

## Hors de l'appareil

Ces couleurs servent à la documentation et aux pages web, jamais à l'écran.

| Nom | Clair | Sombre | Usage |
|---|---|---|---|
| Écume / Abysse | `#F4EFE6` | `#0D1418` | Fond |
| Encre | `#12181C` | `#F4EFE6` | Texte |
| Brume | `#4C5459` | `#A7B0B5` | Texte secondaire |
| Signal | `#FF8200` | `#FF8200` | Grands aplats, avec le texte `#140E08` |
| Signal texte | `#9A4800` | `#FF9A2E` | Liens et accents en texte |
| Houle | `#0F5E66` | `#5CC2CC` | Second accent |
| Refus | `#A8201A` | `#FF8A7A` | Un refus, toujours avec son motif écrit |

Les polices sont Pixelify Sans pour les titres, IBM Plex Sans pour le texte et IBM Plex Mono pour le code et les valeurs. Les angles restent carrés, sans dégradé ni ombre.

## Ce qui est couvert

- **Le pack `Sillage` :** 12 animations, 25 icônes et l'animation de passage de niveau. C'est le pack par défaut d'une nouvelle installation et de réglages qui n'en nomment aucun. Si tes réglages en nomment déjà un autre, ils le gardent : le choix se fait dans Momentum > Interface > Graphics > Asset Pack.
- **Toujours présent :** les diapositives de premier démarrage, l'écran de fin de mise à jour, le logo de l'écran de mise à jour et le fond du Passeport.

Ne changent pas :

- les diapositives `first_start` et le dauphin de l'officiel, qui restent celui de Flipper quand aucun pack n'est choisi
- les icônes du menu principal
- les packs `Momentum` et `WatchDogs`, toujours disponibles
- le nom de l'app Momentum et de ses réglages

## Modifier un visuel

Tout est dessiné par `scripts/sillage_art.py`. Ne retouche pas les PNG à la main : le script les réécrit. Le résultat est identique d'une exécution à l'autre.

```bash
toolchain/arm64-darwin/bin/python3.11 scripts/sillage_art.py
```

```bash
toolchain/arm64-darwin/bin/python3.11 scripts/sillage_art.py --preview documentation/da
```

La première commande réécrit les visuels du firmware. La seconde refait les images de ce document.

Une troisième redessine tout et vérifie ce qui se mesure dans les règles ci-dessus : le format, la cadence, le raccord de la boucle, ce qui bouge sous la barre d'état, une trame qui glisse, le bruit de pixels, les deux fonds noirs, et que le pack du dépôt est bien celui que le script dessine. Elle demande Pillow, et ne dit pas si une animation est réussie.

```bash
python3 scripts/sillage_art_check.py
```
