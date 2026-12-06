# Extension officielle General Data Blueprint Export

L’extension officielle General Data Blueprint Export (`Plugins/OfficialGeneralDataBlueprintExport`) crée des Blueprints d’Actor pour les [membres des données générales](<../../Guide de l’éditeur/Données générales et configuration des textes.md#structure-des-types>) qui n’en ont pas encore. Ouvrez **Extensions → Exporter les données générales vers des Blueprints…** dans un projet ; le projet Game déclare `Enemy`, `Equip`, `Item` et `Player` pour l’export.

Cochez les types à exporter et définissez chaque dossier d’enregistrement sous `Data/Blueprints` en saisissant un chemin relatif au projet ou en choisissant **Parcourir…**. Les dossiers par défaut sont `Data/Blueprints/<type>s` (par exemple `Data/Blueprints/Enemys`, que vous pouvez remplacer par `Data/Blueprints/Enemies`).

Sélectionnez **Exporter** pour créer `BP_<member ID>.json` pour chaque membre non représenté. Chaque Blueprint généré hérite de la classe parente Lua déclarée, lie son champ de membre à l’ID du membre et laisse `texturePath` vide afin que vous puissiez attribuer un visuel dans l’éditeur de Blueprint ; les icônes, les noms d’affichage traduits et les autres valeurs des membres restent dans les données générales.

Avant d’écrire, l’extension analyse les Blueprints existants dans tout `Data` — y compris les Blueprints enfants et les modifications en cours dans la fenêtre du projet. Tout Blueprint dérivé du parent déclaré dont le champ de membre effectif est égal à un ID de membre couvre déjà ce membre (par exemple un Blueprint `Slime` créé à la main dans un autre dossier) ; les exports répétés l’ignorent donc. Si un nom de fichier cible est invalide, déjà occupé ou en collision avec un autre membre du même lot, l’extension répertorie le conflit et crée quand même les Blueprints restants.

## Déclarer un type exportable

Ajoutez un commentaire autonome sur une seule ligne contenant `@general-data-blueprint` et un objet JSON à l’implémentation de la classe Lua sous `Scripts` (par exemple `Scripts/Source/MapActors/Enemy.lua`) :

```lua
-- @general-data-blueprint {"type":"Enemy","parent":"Source.MapActors.Enemy","memberField":"ID"}
```

- **`type` :** clé exacte du type de données générales, déclarée au plus une fois par projet.
- **`parent` :** référence à la classe runtime dont hérite le nouveau Blueprint, qui doit résoudre vers une classe dérivée de `Engine.Actor`. Suivez les [règles de référence du parent Lua](<../../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#héritage>) pour les modules qui renvoient directement une classe ou exposent une classe nommée.
- **`memberField` :** champ de Blueprint modifiable qui reçoit l’ID du membre. Son schéma doit être `string` ou l’énumération de ce type de données générales ; `texturePath` est réservé à la texture de l’Actor.

L’analyse ignore `Scripts/stub`, `.d.lua` et `_meta.lua`. Les types non déclarés (comme `State` dans le projet Game) n’apparaissent pas dans la fenêtre ; les déclarations invalides ou en double sont signalées sous forme de diagnostics.