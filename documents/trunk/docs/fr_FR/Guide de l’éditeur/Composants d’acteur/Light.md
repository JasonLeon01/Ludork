# Composant Light

Attache à un acteur une lumière ponctuelle dynamique — par exemple une lanterne portée ou une torche murale — afin que sa source lumineuse suive la transformation de l’acteur.

`Engine.Actor` et ses classes dérivées exposent `lightComp`, un `Engine.LightComponent` facultatif. Créez l’éclairage des cartes via les composants d’acteur et modifiez les surcharges par instance dans **Infos acteur**.

## Configuration

1. Ajoutez ou ouvrez `lightComp` via le [workflow des composants](<Vue d’ensemble.md#configuration>).
2. Réglez `lightColour` et un `lightRadius` positif (valeurs par défaut : lumière blanche, rayon `16`).
3. Réglez `lightOffset` du centre des limites locales de l’acteur vers la source lumineuse (par défaut `[0, 0]`, transformé avec la rotation et l’échelle de l’acteur). Pour les torches murales, utilisez un acteur de torche distinct et placez `lightOffset` du côté pièce du mur.
4. Modifiez les valeurs par instance dans **Infos acteur**, puis enregistrez le Blueprint ou la carte. Inspectez l’éclairage et les superpositions de portée via [Assistance pour les acteurs et les calques](<../../PreviewHost/Aperçus de carte et de monde.md#aides-pour-les-acteurs-et-les-calques>).

**Guides et API associés :** [LightComponent](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#lightcomponent>) · [Édition des lumières de carte](<../Tilesets, AutoTiles et cartes.md#lumières-et-acteurs>)