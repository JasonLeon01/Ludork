# Source.Components.ChildActorComponent

`ChildActorComponent` déclare un nom de classe et une position relative pour créer et attacher un acteur enfant. Le champ modifiable `childActorComp` est déclaré sur `Source.MapActors.Enemy` et hérité par ses descendants ; voir [Composant ChildActor](<../../../Guide de l’éditeur/Composants d’acteur/ChildActor.md>) pour la configuration dans l’éditeur.

**Source des métadonnées :** `Scripts/Source/Components/ChildActorComponent_meta.lua`

## ChildActorComponent

**Hérite de :** `Engine.Component`

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `className` | `string` | `""` | Nom de la classe d’acteur enfant à instancier. |
| `relativePosition` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Décalage de position relatif à l’acteur propriétaire. |