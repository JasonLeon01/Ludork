# Source.MapActors.ConditionalActor

`ConditionalActor` est une classe de base d’acteur de carte qui contrôle la visibilité à partir d’une condition sur une variable de jeu. Configurez son nom de variable, son opérateur et sa valeur de comparaison pour afficher ou masquer dynamiquement un acteur au runtime.

**Source des métadonnées :** `Scripts/Source/MapActors/ConditionalActor_meta.lua`

**Hérite de :** [`Source.MapActors.MotaActor`](<MotaActor.md>)

## Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `conditionVariable` | `string` | `""` | Sélecteur `InstVar` restreint à `int`, `float`, `bool` et `string`. |
| `conditionOperator` | `string` | `"=="` | Liste déroulante : `==`, `~=`, `>`, `>=`, `<`, `<=`. |
| `conditionValue` | `any` | `0` | `InstVarValue = "conditionVariable"` ; le runtime accepte `number`, `bool` ou `string`. |

Un nom de variable vide laisse inchangée la valeur `visible` définie dans l’éditeur. Sinon, la variable courante et la valeur de comparaison doivent avoir des types scalaires compatibles. Les nombres prennent en charge les six opérateurs ; les booléens et les chaînes ne prennent en charge que l’égalité et l’inégalité. Les variables manquantes, les opérateurs non pris en charge et les types incompatibles ou non pris en charge lèvent des erreurs, sans conversion implicite.

La condition contrôle en continu `setVisible(result, false)` : un résultat `false` masque à nouveau l’acteur. Les acteurs enfants conservent leurs propres paramètres de visibilité et suivent la visibilité effective de leurs ancêtres. Les acteurs masqués conservent leurs instances et leurs abonnements, et le Tick reste régi par `tickable` et le streaming du monde.

`applyConditionVisibility(variables)` évalue la même condition sur la table de variables de jeu fournie et applique la visibilité une seule fois. Elle n’exige aucune scène propriétaire, n’enregistre aucun abonnement et ne diffuse aucun événement de cycle de vie. Une condition vide préserve la visibilité actuelle de l’acteur.

Les acteurs actifs et les aperçus d’étages partagent l’évaluateur scalaire `Source.Utils.ActorVisibility.Evaluate(variable, operator, comparison, authoredVisible, variables)`. Les aperçus appliquent son résultat aux enregistrements d’affichage statiques après avoir restauré les enregistrements de carte, sans créer d’acteurs ni d’abonnements. Un enregistrement masqué reste en cache pour une réévaluation ultérieure, et la visibilité effective d’un enfant exige aussi que ses ancêtres soient visibles.

## Cycle de vie

`onCreate()` s’abonne à `GameInstance:getVariables()` et évalue immédiatement la condition. Un abonnement utilise le chemin de carte actuel et un `getMapTag()` non vide. Plusieurs acteurs peuvent surveiller le même champ indépendamment. Si l’évaluation initiale échoue, l’abonnement est libéré avant de propager l’erreur.

`onDestroy()` et `onWorldSleep()` se désabonnent. `onWorldWake(elapsedSeconds)` s’abonne à nouveau et réévalue les variables courantes. Les redéfinitions en Lua ou dans les Mixins de script doivent appeler `super()`. Les graphes de cycle de vie Blueprint doivent poursuivre l’événement parent ; les graphes de cycle de vie vides du projet Game en héritent automatiquement.

`releaseConditionMonitor()` effectue un nettoyage répétable des abonnements sans changer la visibilité ni les enregistrements de destruction persistants. `ConditionalActor.ReleaseMapMonitors(gameMap)` libère tous les abonnements de condition appartenant à une carte quittée. `SceneMap` l’utilise avant le remplacement et la destruction d’une carte, et libère un arbre d’acteurs du monde supprimé avant de retirer son identité. Couvrir temporairement une scène préserve ses abonnements pour la réentrée.

Aucun abonnement ni état de visibilité dérivé n’est enregistré dans la sauvegarde. Les variables conservent leurs valeurs logiques courantes dans l’instantané de sauvegarde. La restauration de carte retire les placements détruits avant `onCreate`, de sorte que les objets déjà ramassés ne réapparaissent pas.

## Héritage

`Enemy`, `Item`, `Equip`, `DoorBase` et `Teleporter` héritent de cette classe. `Bottle`, `Gem` et les autres Blueprints d’acteurs de carte directs du projet Game utilisent `Source.MapActors.ConditionalActor.ConditionalActor` comme parent. `EnemyDamageText` hérite de `Engine.Actor` et utilise sa propre logique d’indication de dégâts.