# Composant Emitter

Attache directement à un acteur un effet de particule commune GPU — par exemple des flammes, des auras ou des étincelles. Créez les pistes de particules, les textures et les courbes de durée de vie dans [Particules communes](<../Particules communes.md>).

`Engine.Actor` et ses classes dérivées exposent `emitterComp`, un `Engine.EmitterComponent` facultatif. Pour les effets au sein des dispositions UI, utilisez plutôt [Engine.EmitterView](<../Contrôles UI de la palette.md#engineemitterview>).

## Configuration

1. Créez une ressource de particule commune sous `Data/Particles` et prévisualisez-la.
2. Ajoutez ou ouvrez `emitterComp` via le [workflow des composants](<Vue d’ensemble.md#configuration>).
3. Choisissez `resource` dans l’énumération de chaînes dynamique `Enums.Particle` (clé sans extension telle que `Combat/Hit` ; une valeur vide désactive l’effet).
4. Réglez `anchor` sur un point normalisé dans les limites locales de l’acteur (par défaut `[0.5, 0.5]`), puis ajustez `offset`, `rotation` et `scale` par rapport à l’acteur.
5. Laissez `beforeActor` à `false` pour dessiner l’effet immédiatement après le propriétaire, ou activez `true` pour le dessiner immédiatement avant. Les cartes ordinaires et les mondes composites conservent l’ordre de leur liste d’acteurs et de leurs calques ; cette option n’ajoute pas de tri en Y. `sortOrder` ne classe que les pistes de cet émetteur.
6. Enregistrez le Blueprint ou la carte.

**Référence API :** [EmitterComponent](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emittercomponent>)