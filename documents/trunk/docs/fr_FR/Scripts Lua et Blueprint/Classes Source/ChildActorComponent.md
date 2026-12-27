# Source.Components.ChildActorComponent

Tous les modèles de jeu fournissent ce composant Lua. Chaque entrée nommée crée un enfant sur le calque du propriétaire. Voir [la configuration de ChildActor](<../../Guide de l’éditeur/Composants d’acteur/ChildActor.md#configuration>).

**Source des métadonnées :** `Scripts/Source/Components/ChildActorComponent_meta.lua`

## ChildActorComponent

**Hérite de :** `Engine.Component`

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `className` | `string` | `""` | Nom de la classe d’acteur enfant à instancier. |
| `relativePosition` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Décalage de position relatif à l’acteur propriétaire. |

### Création et identité

Le paramètre facultatif `values` du constructeur doit être une table. Les membres omis prennent les valeurs par défaut de la classe effective du composant, y compris celles d’une classe dérivée.

Le moteur appelle `onAttach(owner)` après le `onCreate` du propriétaire. Le composant lit alors `className` et `relativePosition`. Il renvoie un tableau contenant l’acteur créé, ou un tableau vide si aucun enfant n’a été créé. Un nom de classe vide empêche la création. Une classe qui ne dérive pas d’Actor ou une référence à la classe d’un ancêtre provoque une erreur.

Modifier ces champs après la création ne remplace ni ne déplace l’enfant existant. Pour le déplacer, appelez `child:setRelativePosition(position)` sur cet acteur.

`ChildActorComponent.ChildTag(parentTag, componentName)` renvoie le tag de carte utilisé en jeu et dans les aperçus d’étage. Il associe le tag du parent, `/child/` et le nom du composant, en remplaçant `%` par `%25` et `/` par `%2F` dans ce nom. Le composant `LeftLantern` de `Guard` donne `Guard/child/LeftLantern`.

Si l’acteur parent n’a pas de tag de carte, ses enfants n’en ont pas non plus. Ils restent distincts, sans enregistrement de leur position ni de leur destruction. Renommer le composant modifie le tag lors des prochaines créations. Les enregistrements associés à l’ancien tag ne s’appliquent plus. Un acteur ordinaire rattaché manuellement au joueur peut conserver son propre tag de carte. Si ce tag est `Pet`, la position et la destruction de son enfant `Pet/child/Aura` restent enregistrées sur la carte.

Les enfants d’un joueur sont identifiés par son ID et le chemin des composants. Voir [Persistance des acteurs enfants](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>) pour distinguer les cases de carte des décalages relatifs au joueur.
