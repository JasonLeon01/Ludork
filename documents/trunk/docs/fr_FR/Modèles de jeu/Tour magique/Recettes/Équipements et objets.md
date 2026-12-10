# Équipements et objets

Créez des entrées de données générales Item et Equip parallèlement aux Blueprints `Source.MapActors.Item` et `Source.MapActors.Equip`, avec des identifiants d’inventaire stables, des emplacements `Class` correspondants et des graphes de membre ciblés.

## Créer les objets et les équipements

- **Activation et empilement des objets** : définissez `usable` dans les données générales Item pour autoriser l’utilisation depuis l’inventaire, et `cost` pour afficher le nombre d’objets empilés. Le graphe `onUse` décide de consommer ou non l’objet.
- **Graphes de membre des objets** : placez la logique d’activation depuis l’inventaire dans `onUse` et la logique de butin d’ennemi dans `onDrop` (voir [Objets](<../Acteurs, ennemis, objets et équipements.md#objets>) pour les règles des broches `GameplayEventData.target` et `self`).
- **Emplacements et statistiques d’équipement** : faites correspondre le `slot` de chaque enregistrement Equip au dictionnaire d’emplacements de la `Class` active. Placez les bonus de statistiques statiques dans `attrPlus` et réservez les graphes `onEquip` / `onUnequip` aux effets secondaires personnalisés.
- **Icônes** : rangez les icônes d’objets et d’équipements sous `Assets/Icons` et sélectionnez-les via le sélecteur de ressources.

## Exemples de modèles par défaut

- **Équipement (`BP_Equip_Sword_A.json`)** : dérive de `Source.MapActors.Equip` et définit `ID = "Sword_A"` pour relier son enregistrement Equip. Voir [Équipement](<../Acteurs, ennemis, objets et équipements.md#équipement>) pour l’ordre d’exécution de `attrPlus`, `onEquip` et `onUnequip`.
- **Objet (`BP_Item_Key_Y.json`)** : dérive de `Source.MapActors.Item` et définit `ID = "KEY_Y"`, ce qui correspond à la fois à l’enregistrement de la base de données Item et au `needKeyID` de la porte jaune.
- **Possession des capacités et chargement de sauvegarde** : posséder un objet accorde sa capacité `onUse`, et retirer le dernier exemplaire la révoque ; `Player:activateItem` cible ce joueur. Le [chargement de sauvegarde](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#joueurs>) restaure les capacités et les effets de gameplay sauvegardés sans rejouer les graphes `onUse`, `onDrop`, `onEquip` ou `onUnequip`.

> **Important :** renommer un membre de données générales ne met pas automatiquement à jour les références enregistrées dans les Blueprints ou les cartes. Les emplacements `Class` non concordants et les identifiants d’enregistrement inconnus lèvent des erreurs de données explicites.
