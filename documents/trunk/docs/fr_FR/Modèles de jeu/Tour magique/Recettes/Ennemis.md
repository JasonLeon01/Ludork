# Ennemis

Créez un ennemi dont le Blueprint d’acteur physique et les statistiques de combat des données générales restent découplés et réutilisables indépendamment. Assurez-vous que les chemins de Blueprint Item référencés, les identifiants d’effets spéciaux et les clés d’animation existent avant de les relier.

## Créer un Blueprint d’ennemi et son enregistrement de données

1. Ajoutez un membre aux données générales Enemy avec ses statistiques de combat, ses récompenses, ses butins, ses capacités spéciales et ses effets d’attaque. Vous pouvez renseigner `animationKey`, `particleKey` ou les deux.
2. Créez ou dérivez un Blueprint d’ennemi depuis `Source.MapActors.Enemy` (ou une sous-classe compatible) et définissez `ID` sur la clé de ce membre.
3. Configurez les valeurs par défaut de déplacement, de collision et de présentation sur le Blueprint.
4. Implémentez les séquences de défaite personnalisées dans l’événement `onDefeat` de l’acteur Enemy ou dans une capacité de gameplay accordée par une sous-classe. Les données générales Enemy n’ont pas d’événements de membre, et le traitement fixe attend la fin de `onDefeat`.

Placez les algorithmes de combat réutilisables dans des capacités de gameplay, des effets de gameplay ou des modules Lua partagés.

## Exemples de modèles par défaut

- **`BP_Enemy_Slime.json`** : dérive de `Source.MapActors.Enemy` et définit `ID = "Slime"`, ce qui résout `Slime` dans `Data/General/Enemy.json`. Le Blueprint possède les valeurs par défaut physiques et visuelles (texture, rectangle source, vitesse du matériau), tandis que les données générales possèdent `MAXHP`, `ATK`, `DEF`, `EXP`, `GOLD`, `drops`, `special`, `animationKey` et `particleKey`.
- **Effets d’attaque** : `Skeleton` oriente [`SwordSlash` vers sa cible](<../Classes Source/Battler.md>), `Slime` joue uniquement `Sparks`, `Wizard` associe `waterspread` à `WaterRing` et `BigWizard` associe `watershot` à `WaterSplash`.
- **Butins et éclatement à la défaite** : associez les clés `drops` à des chemins de Blueprint Item avec des décalages de cellule `sf.Vector2i` (voir [Ennemis](<../Acteurs, ennemis, objets et équipements.md#ennemis>) pour l’activation des butins, leur persistance et l’ordre du traitement). Activez ou désactivez l’[effet d’éclatement à la défaite des ennemis](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Ressources, audio, vidéo et effets.md#shaders-brouillard-et-transitions>) à l’échelle du projet dans [Configuration système → Gameplay](<../../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-système>).
- **Remplacement Reborn (`GhostSoldier`)** : définit `special.Reborn = "Data.Blueprints.Enemies.BP_Enemy_Skeleton_01"`. À la défaite, le traitement fait apparaître le remplaçant sur la même cellule et le même calque, avec une nouvelle étiquette de placement de carte, afin qu’il persiste à travers les reconstructions de carte et les sauvegardes.

> **Important :** les identifiants d’ennemi inconnus et les enregistrements référencés manquants lèvent des erreurs runtime explicites ; le moteur ne synthétise jamais de définitions de combat de repli.
