# GlobalFunctions.Utils

`GlobalFunctions.Utils` fournit des nœuds de Blueprint polyvalents pour le contrôle de flux, les variables locales et les variables de jeu, la gestion de l’équipe, les attributs, les animations, le bus d’événements et les fonctions communes.

**Source des métadonnées :** `Scripts/GlobalFunctions/Utils_meta.lua`

`RunCommonFunction` partage le contexte local et le propriétaire du graphe de l’appelant, y compris dans les appels imbriqués. `SELF` renvoie ce propriétaire, qui est aussi la valeur par défaut des receveurs de méthode d’instance non connectés à l’intérieur de la fonction commune.

`SUPER(obj, params)` appelle l’implémentation parente de l’événement Blueprint actuel. Voir [Appels d’événements parents](<../Scripts Blueprint/Flux d’exécution, événements et variables.md#appels-dévénements-parents>) pour les règles d’héritage, de tableau de paramètres et de repli sur `nil`.

## Utils

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `IF` | `condition: bool = false` | `int` | Branches d’exécution : `TRUE` (`0`), `FALSE` (`1`). |
| `SetLocalValue` | `valueName: string`, `value: any` | — | Définit une variable locale de nœud dans le contexte de graphe actuel. |
| `GetLocalValue` | `valueName: string`, `default: any` | `value: any` | Pure. Lit une variable locale de nœud et renvoie `default` si elle n’est pas définie. |
| `GetLocalValueRef` | `valueName: string`, `default: any` | `value: any` | Pure. Renvoie une référence modifiable vers une variable locale de nœud. |
| `SetGameVariable` | `valueName: string`, `value: any` | — | Sélecteur `InstVar` sur `valueName` ; `InstVarValue` adapte `value` au type de `valueName`. |
| `GetGameVariable` | `valueName: string`, `default: any` | `value: any` | Pure. Sélecteur `InstVar` sur `valueName` ; `InstVarValue` adapte `default` au type de `valueName`. |
| `GetGameVariableRef` | `valueName: string`, `default: any` | `value: any` | Pure. Renvoie une référence modifiable vers une variable de jeu. `InstVar` sur `valueName` ; `InstVarValue` lie `default` à `valueName`. |
| `AddPlayerByClass` | `playerClass: string = ""`, `mapPath: string = ""`, `position: sf.Vector2i` | — | Sélecteur de classe Blueprint sur `playerClass` (`BlueprintClassVars`) ; `Transfer` relie `position` à `mapPath`. |
| `SetPlayerByClass` | `playerClass: string = ""` | — | Sélecteur de classe Blueprint sur `playerClass` (`BlueprintClassVars`). Change le joueur principal. |
| `RemovePlayerByClass` | `playerClass: string = ""` | — | Sélecteur de classe Blueprint sur `playerClass` (`BlueprintClassVars`). Retire un membre de l’équipe. |
| `AddAnim` | `animName: string`, `position: sf.Vector2f = sf.Vector2f(0, 0)`, `rotation: float = 0`, `scale: sf.Vector2f = sf.Vector2f(1, 1)` | — | Sélecteur `Enums.Animation`. Crée une animation à `position`. |
| `AddAnimOn` | `animName: string`, `actorTag: string`, `rotation: float = 0`, `scale: sf.Vector2f = sf.Vector2f(1, 1)` | — | Sélecteur `Enums.Animation`. Crée une animation centrée sur l’acteur correspondant à `actorTag`. |
| `GetAnimLength` | `animName: string` | `value: float` | Pure. Sélecteur `Enums.Animation`. Renvoie la durée de l’animation. |
| `GetAnimVisualLength` | `animName: string` | `value: float` | Pure. Sélecteur `Enums.Animation`. Renvoie la durée visuelle de l’animation. |
| `SUPER` | `obj: any`, `params: any[] = {}` | `value: bool` | Appelle l’implémentation de l’événement Blueprint parent sur `obj`. |
| `SELF` | — | `value: any` | Pure. Renvoie le propriétaire du graphe actuel. |
| `GetAttrRef` | `obj: any`, `attrName: string` | `value: any` | Pure. Renvoie une référence modifiable vers un champ de composant ou un attribut d’objet. |
| `GetAttr` | `obj: any`, `attrName: string` | `value: any` | Pure. Lit un champ de composant ou un attribut d’objet. |
| `SetAttr` | `obj: any`, `attrName: string`, `value: any` | — | Écrit un champ de composant ou un attribut d’objet. |
| `GetScene` | — | `value: GlobalCore.SceneBase` | Pure. Renvoie la scène active depuis `SceneManager`. |
| `IsValidValue` | `value: any` | `value: bool` | Pure. Renvoie `true` lorsque `value` n’est pas `nil`. |
| `ToShortNumber` | `value: any = 0` | `value: any` | Pure. Formate un nombre en notation abrégée compacte. |
| `RunCommonFunction` | `commonFunctionName: string = ""` | `any` | Sélecteur de fonction commune sur `commonFunctionName` (`CommonFunctionVars`). |
| `RegisterEventBus` | `key: string`, `obj: any`, `functionName: string` | — | Inscrit une méthode d’objet sur le bus d’événements sous `key`. |
| `RegisterEventBusEvent` | `key: string`, `obj: any`, `eventName: string` | — | Inscrit un événement Blueprint sur le bus d’événements sous `key`. |
| `UnregisterEventBus` | `key: string` | `value: bool` | Désinscrit du bus d’événements tous les gestionnaires de `key`. |
| `UnregisterEventBusEvent` | `key: string`, `obj: any` | `value: bool` | Désinscrit du bus d’événements le gestionnaire d’événement de `obj` pour `key`. |
| `TriggerEventBus` | `key: string`, `kwargs: any = {}` | — | Déclenche tous les gestionnaires du bus d’événements inscrits sous `key`. |
| `TriggerBlueprintEvent` | `obj: any`, `eventName: string` | — | Déclenche l’événement Blueprint nommé sur `obj`. |
| `BackToTitle` | — | — | Revient à la scène de titre. |
| `Print` | `message: any = ""` | — | Journalise `message` dans la sortie console. |
| `EXEC` | `script: string = ""` | — | Exécute une chaîne de script Lua. |
| `GetSelfAttr` | `attrName: string` | `value: any` | Pure. Lit un champ de composant ou un attribut sur le propriétaire du graphe actuel. |
| `SetSelfAttr` | `attrName: string`, `value: any` | — | Écrit un champ de composant ou un attribut sur le propriétaire du graphe actuel. |
| `IfPlayerOverlaps` | — | `value: bool` | Pure. Indique si le joueur chevauche l’acteur actuel. |
| `IfGameVar` | `varName: string = ""`, `op: string = "=="`, `value: any` | `bool` | Branches d’exécution : `TRUE` (`true`), `FALSE` (`false`). Liste déroulante `op` : `==`, `!=`, `<`, `<=`, `>`, `>=`. `InstVar` sur `varName` ; `InstVarValue` lie `value` à `varName`. |

`AddPlayerByClass` mémorise la carte et la cellule du nouveau membre sans changer le joueur principal. `SetPlayerByClass` déplace cette classe vers `playerKeys[1]`, réassocie l’UI de la scène et charge la carte mémorisée.

`GetAttr` et une lecture via `GetAttrRef` renvoient tous deux la valeur du champ de composant lorsqu’elle n’est pas `nil` ; sinon, ils lisent l’attribut de l’objet. Tous deux préservent `false`, `0` et les chaînes vides, et tous deux lèvent une erreur lorsqu’aucune valeur non `nil` n’existe. Lire le `tag` d’un acteur renvoie sa valeur de chaîne, qui peut se connecter directement à l’entrée `refActorTag` des nœuds de dialogue.
