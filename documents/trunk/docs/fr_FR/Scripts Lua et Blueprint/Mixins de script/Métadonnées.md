# Métadonnées de Mixin de script

Le fichier compagnon `_meta.lua` d’un Mixin de script expose des champs modifiables à l’éditeur de Blueprint. Il doit retourner `_METADATA` contenant exactement un type dont le nom correspond au nom du fichier de script ; il ne déclare ni méthodes runtime, ni entrées de nœud de Blueprint, ni hiérarchie d’héritage.

```lua
local _METADATA = {
    KeyDoor = {
        attrs = {
            "needKeyID",
            "needKeyCount",
        },
        needKeyID = {
            type = { enum = "Enums.GeneralData.Item", valueType = "string" },
            default = "",
        },
        needKeyCount = {
            type = "int",
            default = 1,
        },
    },
}

return _METADATA
```

## Règles

- `attrs` est un tableau dense et ordonné de noms de champs uniques et non vides.
- Chaque champ listé est une table avec un `type` valide.
- `default`, lorsqu’il est présent, est une donnée pure finie, acyclique et convertible en JSON. Un champ absent à la fois des attributs enregistrés et de `default` est purement schématique.
- `bases` est absent ou est une table vide ; l’héritage Blueprint fournit la classe de base.
- La table racine ne contient ni second type, ni fonction, ni userdata, ni coroutine, ni accès à un état externe.
- Les décorateurs d’éditeur affinent les contrôles du panneau Détails sans changer les valeurs runtime ; voir [Noms d’éditeur et décorateurs](<../Scripts Blueprint/Schéma des métadonnées et décorateurs.md#noms-déditeur-et-décorateurs>) pour les sélecteurs de ressources et de variables de jeu.

Les métadonnées du mixin déclarent leurs champs directement pour le Blueprint. Stockez les surcharges locales dans `attrs` et ne répétez pas les champs du mixin dans `attrDefs`. Réservez `attrDefs` aux champs supplémentaires définis par le Blueprint (dont les descendants héritent des types et des valeurs par défaut). Les déclarations manquantes et les collisions avec des champs hérités ou du mixin font échouer le chargement ; voir [Déclarations d’attributs Blueprint](<../Scripts Blueprint/Schéma des métadonnées et décorateurs.md#déclarations-dattributs-de-blueprint>).