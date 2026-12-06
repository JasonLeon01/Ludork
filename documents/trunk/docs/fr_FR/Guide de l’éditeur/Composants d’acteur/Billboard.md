# Composant Billboard

Affiche au-dessus d’un acteur une pile verticale d’images et de texte — par exemple une plaque de nom ou une invite d’interaction — lorsque le joueur s’approche à portée.

`Engine.Actor` et ses classes dérivées exposent `billboardComp`, un `Engine.BillboardComponent` facultatif. Gérez-le avec le [workflow commun des composants](<Vue d’ensemble.md#configuration>).

## Configuration

1. Ajoutez ou ouvrez `billboardComp` sous **Composants**.
2. Réglez `showRange` sur la distance maximale entre le joueur et l’acteur, en pixels logiques de carte (par défaut `128`).
3. Utilisez **+** et **-** dans `items` pour ajouter ou retirer des entrées de haut en bas, et cliquez sur **...** à côté du résumé d’une entrée pour la modifier.
4. Choisissez `text` pour configurer le contenu textuel, la taille de police (par défaut `12`) et la couleur, ou `image` pour sélectionner une image via `path` (qui correspond au champ `image` de l’API du runtime). Changer le type d’une entrée conserve les champs masqués.
5. Enregistrez le Blueprint ou la carte.

**Référence API :** [BillboardComponent et BillboardItem](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#billboardcomponent>)