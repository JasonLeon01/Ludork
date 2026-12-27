# Composant Emitter

Attache directement à un acteur un effet de particule commune GPU — par exemple des flammes, des auras ou des étincelles. Créez les pistes de particules, les textures et les courbes de durée de vie dans [Particules communes](<../Particules communes.md>).

Chaque `Engine.EmitterComponent` conserve son propre état de lecture, même lorsque deux émetteurs partagent la même ressource. Dans les interfaces, utilisez [Engine.EmitterView](<../Contrôles UI de la palette.md#engineemitterview>).

## Configuration

1. Créez une ressource de particule commune sous `Data/Particles` et prévisualisez-la.
2. Dans la [liste des composants](<Vue d’ensemble.md#configuration>), ajoutez ou sélectionnez **Composant émetteur**.
3. Choisissez `resource` dans l’énumération de chaînes dynamique `Enums.Particle` (clé sans extension telle que `Combat/Hit` ; une valeur vide désactive l’effet).
4. Réglez `anchor` sur un point normalisé dans les limites locales de l’acteur (par défaut `[0.5, 0.5]`), puis ajustez `offset`, `rotation` et `scale` par rapport à l’acteur.
5. Laissez `beforeActor` à `false` pour dessiner les couleurs des particules juste après le propriétaire, ou passez-le à `true` pour les dessiner juste avant. Les cartes ordinaires et les mondes composites conservent l’ordre des acteurs et des calques sans tri en Y ; `sortOrder` ne classe que les pistes de cet émetteur, et aucun de ces deux réglages ne limite la [distorsion](<../Particules communes.md#distorsion>). Les émetteurs placés du même côté de l’acteur se dessinent dans l’ordre des composants.
6. Enregistrez le Blueprint ou la carte.

Sur un acteur mobile, utilisez une [traînée](<../Particules communes.md#rubans-et-traînées>) pour suivre l’origine transformée de la piste. Les événements sonores se déclenchent à la position courante de l’émetteur sur la carte.

**Référence API :** [EmitterComponent](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emittercomponent>)
