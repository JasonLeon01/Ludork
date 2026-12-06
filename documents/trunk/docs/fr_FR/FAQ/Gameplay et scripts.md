# Gameplay et scripts

## Quand utiliser Blueprint, Lua ou un Mixin de script ?

Les graphes Blueprint définissent visuellement les événements et le flux d’exécution. Les classes Lua fournissent des systèmes réutilisables et des types de gameplay, tandis que les Mixins de script attachent un comportement Lua directement à une classe Blueprint. Une chaîne d’héritage de Blueprints doit utiliser de façon cohérente soit le mode graphe, soit le mode Mixin de script. Voir [Runtime Lua et modules](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#runtime-lua-et-modules>).

## Peut-on recharger Lua sans redémarrer le jeu ?

Pour un jeu lancé depuis l’éditeur qui utilise des sources Lua non empaquetées, enregistrez vos modifications et saisissez `$r` dans **Console**. Le rechargement à chaud met à jour les fonctions existantes tout en préservant la scène, les objets et l’état du runtime. Il ne réexécute pas `Entry.lua` et ne recharge ni le JSON, ni les ressources UI, ni les métadonnées, ni les déclarations, ni le code natif ; les modifications structurelles ou de données nécessitent un redémarrage. Les scripts empaquetés ou uniquement en bytecode ne peuvent pas être rechargés à chaud. Voir [Rechargement à chaud de Lua](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#rechargement-à-chaud-de-lua>).