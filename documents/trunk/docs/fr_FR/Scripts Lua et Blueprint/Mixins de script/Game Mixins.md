# Mixins de script de jeu

Le Gameplay par défaut inclut les exemples de Mixins de script ci-dessous. Chacun exige la capacité parentale indiquée, son fichier compagnon `_meta.lua` et les données ou la configuration de projet référencées.

| Script | Capacité parentale | Comportement |
|---|---|---|
| `Consumables/Bottle.lua` | Acteur avec collision | Détecte le joueur, restaure `HP`, joue un son configuré et détruit l’objet à ramasser. |
| `Consumables/Gem.lua` | Acteur avec collision | Ajoute une valeur à un attribut direct du joueur ou au champ correspondant d’un composant. |
| `Doors/Door.lua` | `DoorBase` | S’ouvre à la collision et se protège contre les ouvertures répétées. |
| `Doors/KeyDoor.lua` | Blueprint de porte à Mixin de script | Exige et consomme un objet configuré des données générales avant d’appeler la méthode de collision parente. |
| `Doors/ConditionDoor.lua` | `DoorBase` | N’active la scrutation que lorsqu’une variable de jeu est configurée, et ouvre la porte une fois le seuil atteint. |

Pour des guides de configuration complets, voir [Consommables](<../Gameplay par défaut/Recettes/Consommables.md>) et [Portes](<../Gameplay par défaut/Recettes/Portes.md>).