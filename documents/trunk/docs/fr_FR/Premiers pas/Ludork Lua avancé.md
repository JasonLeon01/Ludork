# Ludork Lua avancé

La bibliothèque Standard de Ludork installe des classes natives, des conteneurs, des fonctions utilitaires mathématiques et de chaînes, des analyseurs de configuration et des API asynchrones coopératives avant l’exécution de `Scripts/Entry.lua`, sans `require`. Ses déclarations se trouvent dans `Scripts/stub/Standard.d.lua` et `Scripts/stub/Class.d.lua` ; `Engine`, `GlobalCore`, `GlobalFunctions` et LuaSF ont des liaisons distinctes.

## Classes Ludork

Créez une table de définition ordinaire, sans métatable, ajoutez-y des valeurs par défaut et des méthodes, puis renvoyez `class(definition, ...)`. La définition ne doit pas déjà être finalisée, chaque base doit être une classe Ludork finalisée ou un type natif enregistré, et les bases en double sont rejetées. L’ordre des bases détermine l’ordre de résolution des méthodes (MRO) C3 utilisé pour rechercher les membres hérités.

```lua
local Engine = require("Engine")

local Actor = Engine.Actor

local Pickup = {}

Pickup.count = 1
Pickup.sound = ""

function Pickup:init(texture, tag)
    Actor.init(self, texture, tag)
    self._collected = false
end

return class(Pickup, Actor)
```

### Valeurs par défaut et état des instances

Placez sur la table de définition les valeurs par défaut modifiables ou héritables avant de finaliser la classe. Cela inclut les champs décrits par les métadonnées, les valeurs de création `default*` et les identifiants modifiables dans un Blueprint. Déclarez [les composants nommés](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#composants-nommés-des-acteurs>) dans les métadonnées de l’acteur.

`init` applique les arguments du constructeur et crée l’état propre à chaque instance. Copiez les valeurs par défaut mutables de la classe chaque fois que chaque instance doit posséder une valeur indépendante :

```lua
local RouteFollower = {}

RouteFollower.speed = 96.0
RouteFollower.defaultRoute = {}

function RouteFollower:init()
    self._route = deepcopy(self.defaultRoute)
    self._routeIndex = 1
end

return class(RouteFollower)
```

> **Important :** N’initialisez pas une valeur par défaut publique uniquement dans `init`. Les sous-classes et la découverte Blueprint lisent les valeurs par défaut dans la table de la classe.

Un `nil` explicite restauré depuis Blueprint, un composant ou les données générales est stocké comme champ propre qui surcharge les valeurs par défaut héritées ; l’héritage, `copy` et `deepcopy` le préservent. Affecter `nil` en Lua efface cette surcharge et rétablit la recherche par héritage. Les propriétés natives ainsi que les getters et setters Lua suivent leurs règles normales de recherche et d’appel.

### Construction, cycle de vie et héritage

- **Construction :** `Type.new(...)` construit une instance et appelle `init`. Les classes finalisées sont également appelables ; suivez la convention des modules voisins. Une classe sans `init` n’accepte aucun argument, sauf si une unique racine native définit son contrat de constructeur. Appelez explicitement les initialiseurs requis des bases natives.
- **Application différée des propriétés natives :** Avant la construction d’une racine native, les affectations typées de ses propriétés sont stockées sur l’objet composite et appliquées pendant l’initialisation de la base native. L’accès aux propriétés natives cible cette racine ; les getters et setters de script se résolvent à partir des classes de script, et les erreurs des setters se propagent à l’appelant.
- **Cycle de vie et libération :** Les méthodes de cycle de vie telles que `onCreate`, `onTick` et `onDestroy` ne s’exécutent que lorsque le contrat du runtime dont elles relèvent les appelle. `instance:dispose()` exécute l’implémentation résolue au plus une fois, libère la propriété native et les champs de l’instance, et n’est pas répétée par le ramasse-miettes.
- **Appels à super et héritage multiple :** Dans une méthode, `super()` résout l’implémentation suivante à partir de la classe qui définit la méthode ; utilisez `super(ClassName, self)` lorsqu’un rappel indirect rend ambiguë la classe propriétaire. L’héritage multiple est pris en charge, et l’ordre déclaré des bases doit rester stable.
- **Mixins de script :** Les [Mixins de script](<../Scripts Lua et Blueprint/Mixins de script/Contrat du runtime.md>) utilisent des rappels de cycle de vie au lieu de `init`.

### Utilitaires de classe

| API | Rôle |
|---|---|
| `Class.isInstance(value, target)` | Teste un type Lua brut ou une instance par rapport au MRO complet d’une classe. |
| `Class.isSubclass(value, target)` | Teste une classe par rapport à son MRO complet. |
| `Class.type(value)` | Renvoie sa classe Ludork ou son type natif de repli. |
| `Class.hasOwnField(value, key)` | Teste si un champ est stocké directement. |
| `Class.getMro(value)` | Renvoie un tableau MRO détaché. |
| `Class.getParameterNames(callable)` | Renvoie les noms des paramètres déclarés, sans `self`. |
| `Class.constructNamed(type, values)` | Associe des valeurs nommées aux paramètres de `init` et construit l’instance. |
| `Class.super(cls?, self?)` / `super(...)` | Résout l’implémentation suivante dans le MRO actif. |
| `Class.monitor` / `Class.unmonitor` | Ajoute ou retire un abonnement nommé à un champ. |
| `Class.MISSING` | Sentinelle utilisée lorsqu’un champ surveillé n’avait pas de valeur précédente. |

Utilisez `Class.monitor(target, name, callback, params?, notifyEqualWrites?, identifier?)` pour vous abonner aux écritures sur un champ de table ou de userdata sans appeler `callback` immédiatement, et `Class.unmonitor(target, name, identifier?)` pour retirer cet abonnement :

- **Identifiants et ordre :** `identifier` vaut `""` par défaut. Un nouvel enregistrement avec le même identifiant remplace cet abonnement sur place ; les abonnements d’identifiants distincts s’exécutent dans l’ordre d’enregistrement. `Class.unmonitor` ne retire que l’abonnement nommé et ignore ceux qui n’existent pas.
- **Filtrage des valeurs et arguments :** Les champs surveillés rejettent les affectations de `nil` et ne notifient que lorsque leur valeur visible change, sauf si `notifyEqualWrites` vaut `true`. Une valeur auparavant absente ou explicitement `nil` est signalée comme `Class.MISSING`. Chaque rappel reçoit `(oldValue, newValue, ...)`, suivis des entrées de `params`.
- **Réentrance et erreurs :** Les affectations réentrantes prennent effet pendant que chaque abonnement supprime sa propre récursion. Les erreurs des rappels interrompent la distribution et se propagent sans annuler l’affectation.
- **Distribution sur instantané et démontage :** La distribution parcourt un instantané des abonnements : retirer ou remplacer un abonnement avant son tour saute l’ancien rappel, et les rappels nouvellement enregistrés ne démarrent qu’aux affectations suivantes. Retirer le dernier abonnement rétablit le stockage ordinaire du champ et la métatable d’origine de la table.
- **Champs natifs :** Pour un champ natif modifiable, le rappel reçoit les valeurs lues avant et après une écriture réussie. Abonnez-vous directement sur le propriétaire du champ — par exemple `Class.monitor(actor.surfaceProperties, "opacity", callback)` — afin que les écritures sur `actor.surfaceProperties.opacity` déclenchent l’abonnement ; remplacer l’objet entier ou le modifier en interne en C++ ne déclenche pas de notification champ par champ.

### Vérifications de type

Utilisez `Class.isInstance` pour toute vérification de type. Sa cible peut être une classe Ludork finalisée ou une classe native enregistrée, ou un nom de type Lua exact : `nil`, `boolean`, `number`, `string`, `function`, `userdata`, `thread` ou `table`.

```lua
if Class.isInstance(value, "string") then
    print(string.upper(value))
end

local isActor = Class.isInstance(actor, Actor)
local isNativeVector = Class.isInstance(position, sf.Vector2f)
local isInteger = Class.isInstance(value, "number") and math.type(value) == "integer"
```

Les cibles de chaîne préservent la sémantique de `type` en Lua : les conteneurs natifs sont des userdata, et les tables appelables sont signalées comme des tables. Les noms inconnus renvoient `false` ; les cibles qui ne sont ni des chaînes ni des tables lèvent des erreurs d’argument. N’appelez `math.type` qu’après une vérification de nombre, n’utilisez `Class.type` que lorsque la valeur de type résolue est nécessaire, et ne comparez jamais le résultat de `type` en Lua avec `==` ou `~=`.

## Valeurs de vérité et copies du projet

`bool(value)` de Ludork étend les [valeurs de vérité de Lua](<Bases du Lua.md#opérateurs>) : `0`, les chaînes vides, les tables vides et les conteneurs natifs vides comptent aussi comme `false`. Utilisez des comparaisons explicites à `nil` lorsque l’absence est une valeur de protocole distincte.

| API | Comportement |
|---|---|
| `copy(value)` | Copie superficielle des tables et des valeurs natives prises en charge. |
| `deepcopy(value)` | Copie récursive des clés et des valeurs, en préservant les alias et les cycles. |
| `asizeof(value)` | Estime, en octets, la mémoire détenue par un graphe de valeurs Lua ou natif. |

Pour les types de valeurs liés connus, appelez directement `value:copy()` ou `value:deepcopy()` (par exemple `position:copy()`, `rect:copy()` ou `colour:copy()`) pour produire des valeurs indépendantes. Les fonctions globales `copy` et `deepcopy` traitent les tables Lua et les graphes dynamiques, en déléguant les valeurs liées prises en charge aux mêmes points d’entrée LuaGlue. Les ressources sans politique de copie par valeur sont renvoyées par référence plutôt que copiées.

Pour les tables surveillées, `copy` et `deepcopy` copient les valeurs logiques actuelles des champs et préservent la métatable d’origine, sans le proxy de surveillance ni les abonnements. Les valeurs copiées peuvent être sauvegardées normalement ; les abonnements appartiennent aux instances vivantes et doivent être réenregistrés après le chargement.

## Conteneurs natifs

`list`, `tuple` et `dict` sont des conteneurs natifs. Ils ne remplacent pas les tables Lua exigées par JSON, les métadonnées, les valeurs Blueprint ou les liaisons Core.

```lua
local route = list("north", nil, "east")
local position = tuple(4, 7)
local visited = dict {
    [position] = true,
}
```

| Type | Opérations principales |
|---|---|
| `list` | `append`, `extend`, `insert`, `pop`, `remove`, `clear`, `index`, `count`, `contains`, `reverse`, `sort`, `copy`, `unpack`, `toTable` |
| `tuple` | `index`, `count`, `contains`, `unpack`, `toTable` |
| `dict` | `get`, `setdefault`, `update`, `pop`, `remove`, `clear`, `contains`, `keys`, `values`, `items`, `copy`, `toTable` |

- **Construction et indexation :** `list(...)` et `tuple(...)` stockent les arguments dans des emplacements indexés à partir de 1 ; un argument unique de type table, `list` ou `tuple` est copié superficiellement comme séquence. `dict(mapping?)` copie une table d’association. Les tuples rejettent `nil`, tandis que les listes et les dictionnaires préservent les emplacements et les valeurs `nil`. Les indices de séquence négatifs sont invalides, et les écritures et insertions dans une liste doivent viser un emplacement existant ou `#value + 1`.
- **Itération et recherche :** `ipairs` natif visite les emplacements `nil` des listes, l’itération de `dict` préserve l’ordre d’insertion, et une modification structurelle pendant l’itération lève une erreur. `dict:get(key, default)` n’utilise `default` que lorsque la clé est absente ; `dict:contains(key)` distingue l’absence d’un `nil` stocké. Sur `dict`, les noms de méthode ont priorité sur les clés de chaîne du même nom ; lisez-les donc avec `value:get("get")` ou `dict.get(value, "get")`.
- **Modification et instantanés :** Retirez les entrées d’un dictionnaire avec `remove` ou `pop` plutôt qu’avec `dictionary[key] = nil`. `remove` indique s’il a trouvé la clé ; `pop` lève une erreur sur une clé absente, sauf si une valeur par défaut est fournie. `list:pop()` retire le dernier emplacement par défaut, `list:remove` lève une erreur lorsque sa valeur est absente et `list:sort(compare?)` est stable. `dict:keys()` et `dict:values()` renvoient des instantanés `list` dans l’ordre d’insertion ; `dict:items()` est un itérateur paresseux.
- **Égalité et clés de tuple :** Les listes et les dictionnaires se comparent structurellement, y compris pour les graphes cycliques. Les tuples servent de clés immuables pour les dictionnaires natifs : les booléens, les nombres finis, les chaînes et les tuples imbriqués se comparent par valeur, tandis que les valeurs mutables ou par référence se comparent par identité. `nil` et les clés de tuple numériques non finies sont invalides. Les tables Lua ordinaires hachent les userdata de tuple par identité.

### Frontières de conversion

`toTable` convertit récursivement les conteneurs natifs en préservant les alias et les cycles. Les listes et tuples convertis conservent la forme d’un tableau JSON lorsqu’ils sont vides ou imbriqués, les emplacements `nil` des listes et les valeurs de dictionnaire deviennent `cjson.null`, et les clés de tuple deviennent des chaînes compactes telles que `(1,2)` (échec en cas de collision avec une clé de chaîne existante). Les encodeurs JSON, les métadonnées, les valeurs Blueprint et les liaisons Core n’effectuent pas cette conversion automatiquement.

Utilisez plutôt des tableaux d’enregistrements lorsque l’identité des clés doit être reconstruite après le chargement.

## Extensions mathématiques

Standard ajoute ces fonctions à la bibliothèque `math` de Lua. Sauf pour `isFinite`, les arguments doivent être des nombres Lua finis (convertissez explicitement les chaînes numériques avec `tonumber`). Les plages invalides, les débordements arithmétiques et les résultats entiers hors de la plage des entiers Lua lèvent des erreurs. `gcd` et `lcm` exigent des entiers Lua, et `round` et `trunc` préservent exactement les entrées entières.

`lerp`, `inverseLerp` et `remap` prennent en charge les intervalles inversés et l’extrapolation sans bornage.

| API | Comportement |
|---|---|
| `math.isFinite(value)` | Renvoie `true` pour les nombres Lua finis, `false` sinon. |
| `math.clamp(value, min, max)` | Renvoie un flottant contraint à `[min, max]`. Exige `min <= max`. |
| `math.lerp(a, b, t)` | Interpole linéairement de `a` à `b` selon `t`. |
| `math.round(value)` | Arrondit à l’entier le plus proche ; à mi-chemin exact, choisit l’entier pair. |
| `math.trunc(value)` | Tronque vers zéro et renvoie un entier, contrairement à la conversion exacte de `math.tointeger`. |
| `math.isNearZero(value, epsilon=0.1)` | Teste `abs(value) < epsilon`. Exige `epsilon >= 0`. |
| `math.gcd(a, b)` | Renvoie le plus grand commun diviseur, positif ou nul. `gcd(0, 0)` vaut `0`. |
| `math.lcm(a, b)` | Renvoie le plus petit commun multiple, positif ou nul, ou `0` si l’un des arguments vaut `0`. |
| `math.sign(value)` | Renvoie l’entier `-1`, `0` ou `1`. Les deux zéros signés renvoient `0`. |
| `math.inverseLerp(a, b, value)` | Renvoie `(value - a) / (b - a)`. Exige `a ~= b`. |
| `math.remap(value, inMin, inMax, outMin, outMax)` | Projette proportionnellement l’intervalle d’entrée sur l’intervalle de sortie. Exige `inMin ~= inMax`. |
| `math.smoothstep(edge0, edge1, value)` | Borne la position normalisée `t` à `[0, 1]`, puis renvoie `t²(3 − 2t)`. Exige `edge0 < edge1`. |
| `math.moveTowards(current, target, maxDelta)` | Se déplace d’au plus `maxDelta` sans dépasser la cible. Exige `maxDelta >= 0`. |

## Extensions de chaînes et de tables

Standard ajoute ces fonctions utilitaires aux bibliothèques existantes de Lua :

| API | Rôle |
|---|---|
| `string.pformat` | Formate des champs positionnels `{}` ou des champs `{name}` à partir d’une table d’association passée en dernier argument. `{{` et `}}` échappent les accolades. |
| `string.contains`, `string.startsWith`, `string.endsWith` | Teste le contenu ou les extrémités d’une chaîne. |
| `string.isEmpty`, `string.isBlank` | Teste si le texte est vide ou composé uniquement d’espaces. |
| `string.strip`, `string.stripLeading`, `string.stripTrailing` | Retire les espaces Unicode. |
| `string.replace`, `string.split` | Remplace ou découpe du texte. |
| `string.utf8Length`, `string.utf8Slice` | Mesure ou découpe par points de code UTF-8. |
| `string.graphemeLength` | Compte les groupes de graphèmes Unicode (caractères tels que l’utilisateur les perçoit). |
| `string.stripUnicode` | Retire les caractères Unicode `White_Space` aux deux extrémités. |
| `table.contains`, `table.index` | Recherche dans un tableau Lua dense avec l’égalité Lua, en s’arrêtant au premier emplacement `nil`. |
| `table.orderedStringKeys` | Renvoie d’abord les clés préférées, puis les autres clés de chaîne triées. |

## Plateforme, configuration et fichiers

`PLATFORM` est le nom de cible en minuscules (`win32`, `darwin`, `ios`, `android`, `ohos`, `web` ou le nom de système CMake). `LUDORK_MOBILE` et `LUDORK_DESKTOP` exposent la catégorie d’hôte du runtime : sur HarmonyOS, les téléphones et les tablettes indiquent mobile, et les appareils 2-en-1 indiquent desktop. Ne déduisez pas la plateforme des chemins ou des variables d’environnement.

`LUDORK_ENABLE_VIRTUAL_JOYSTICK` est un booléen qui indique si le lecteur actuel inclut le joystick virtuel (consultez [Hôtes d’application et options de compilation](<../Développement C++ natif/Compilation et organisation des modules.md#hôtes-dapplication-et-options-de-compilation>)). Pour lire ou modifier sa visibilité, utilisez [`VIRTUAL_JOYSTICK_OBJ`](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Entrées et services.md#virtualjoystick>) lorsque cet objet est disponible.

Standard initialise la variable globale booléenne `DEBUG` avant l’exécution de `Scripts/Entry.lua`. Elle vaut `true` pour un client compilé avec la configuration `Debug` de CMake, même avec les optimisations activées, et `false` pour toute autre configuration. Utilisez `if DEBUG then` pour réserver un raccourci aux versions Debug. Cette variable est indépendante du [débogage en direct](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#débogage-en-direct>). Elle ne renseigne ni sur l’empaquetage du jeu ni sur la configuration de compilation du serveur.

`configparser.ConfigParser()` fournit `read`, `write`, `has_section`, `add_section`, `get`, `getfloat`, `getint`, `getboolean` et `set`. `read(path)` et `write(path)` choisissent le plist XML pour une extension `.plist` (insensible à la casse), uniquement sur macOS ; tous les autres chemins, y compris les fichiers `.ini` explicites sur macOS, utilisent INI. Utilisez [l’API de chemin de configuration du jeu](<../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#configuration>) pour le fichier de configuration de jeu par défaut de la plateforme.

`read(path)` renvoie `false` uniquement si le fichier n’existe pas, et laisse les réglages actuels du parseur inchangés en cas d’échec de lecture. `write(path)` écrit un fichier temporaire dans le même répertoire puis remplace la destination de façon atomique, en préservant le fichier précédent si le remplacement échoue. Les deux opérations lèvent une erreur si la cible est un répertoire, un lien symbolique (même rompu) ou un point de réanalyse Windows qui redirige le chemin.

Les plist de configuration contiennent un unique dictionnaire racine dont les clés nomment les sections, et chaque section est un dictionnaire de clés et de valeurs de chaîne (y compris les nombres et les booléens écrits sous forme de texte) :

```xml
<plist version="1.0">
  <dict>
    <key>Main</key>
    <dict>
      <key>scale</key><string>1.25</string>
      <key>verticalsync</key><string>true</string>
    </dict>
  </dict>
</plist>
```

- **Restrictions des plist :** Les plist binaires et les valeurs non textuelles (`<integer>`, `<real>`, `<true/>`, les tableaux ou les dictionnaires imbriqués) ne sont pas pris en charge, et les clés qui ne diffèrent que par la casse au sein d’une même section sont rejetées. Les sections et les chaînes vides, le texte Unicode et les espaces intérieurs sont préservés ; les caractères XML tels que `&` et `<` sont échappés à l’écriture.
- **Sensibilité à la casse et conversion :** Les noms de section sont sensibles à la casse ; les clés sont insensibles à la casse tout en conservant la casse du dernier appel à `set`. Les valeurs sont stockées sous forme de chaînes et converties à la lecture par `getfloat`, `getint` et `getboolean` (`1`/`yes`/`true`/`on` valent `true` ; `0`/`no`/`false`/`off` valent `false`, sans tenir compte de la casse ni des espaces environnants). Les valeurs absentes ou les conversions échouées renvoient la valeur de repli ou `nil`.
- **Fusion et erreurs de lecture :** Les lectures réussies répétées fusionnent dans les sections existantes et préservent les clés sans rapport. `read` renvoie `false` si le fichier est absent (INI renvoie aussi `false` en cas d’échec d’ouverture) ; un plist existant illisible, mal formé ou non pris en charge lève une erreur et laisse les sections existantes inchangées.
- **Atomicité de l’écriture :** `write` sérialise avant d’ouvrir la destination, de sorte qu’un échec de sérialisation laisse le fichier existant intact ; les erreurs d’écriture de fichier lèvent une erreur.

`locale.getdefaultlocale()` renvoie la paire de locale de l’hôte.

Extensions du système de fichiers :

| API | Rôle |
|---|---|
| `os.getcwd`, `os.listdir` | Lit le répertoire courant, ou les noms triés des entrées directes relatifs à ce répertoire. |
| `os.createDirectories` | Crée un chemin de répertoire UTF-8 et tous les parents manquants ; les répertoires existants sont acceptés. |
| `os.removeFile` | Supprime le fichier à un chemin UTF-8. Les fichiers absents et les échecs lèvent une erreur. Ne remplace pas `os.remove`. |
| `os.path.join`, `os.path.splitext`, `os.path.basename`, `os.path.dirname`, `os.path.abspath` | Construit ou inspecte des chemins. |
| `os.path.isdir`, `os.path.isfile` | Teste des chemins de répertoire ou de fichier existants. Les chemins absents renvoient `false` ; les erreurs d’inspection se propagent. |
| `os.path.getmtime` | Renvoie l’horodatage de modification d’un fichier. |

`os.listdir`, `os.path.isdir`, `os.path.isfile` et `io.open` n’accèdent qu’au système de fichiers réel ; les chemins `/Game/Assets/...` ne fonctionnent qu’avec les API de ressources de Ludork. Pour des Data empaquetées, `os.path.getmtime("Data/...")` renvoie l’horodatage du fichier `.ldpak` qui les contient ; les autres API du système de fichiers n’exposent pas les entrées d’archive.

Fonctions globales de codec préservant les données binaires :

| API | Rôle |
|---|---|
| `zlib.compress`, `zlib.decompress` | Compresse des données au format zlib, ou décompresse des données zlib ou gzip. |
| `base64.encode`, `base64.decode` | Encode ou décode en Base64. Le décodage accepte les espaces et un bourrage valide, et rejette les données mal formées. |

## Tâches coopératives et lots de fichiers

`asyncio.create_task(callback, ...)` planifie une tâche coopérative et renvoie son descripteur. Dans une tâche, appelez `asyncio.sleep(seconds)` pour un délai ou `asyncio.await(operation)` pour attendre un résultat asynchrone pendant que la boucle de jeu continue. Si une tâche lève une erreur d’exécution Lua, le moteur termine la tâche, journalise sa trace de pile Lua et continue d’exécuter les autres tâches.

Utilisez `asyncio.create_required_task(callback, ...)` pour les opérations qui doivent réussir afin que le jeu fonctionne. Cette fonction accepte les mêmes arguments et renvoie le même type de descripteur, mais une erreur Lua non gérée dans une tâche requise met fin à la session de jeu.

Dans Tour magique, les tutoriels configurés et les dialogues peuvent se succéder lorsque `SceneMap` est active.

```lua
local Dialogue = require("GlobalFunctions.Dialogue")
local Mota = require("GlobalFunctions.Mota")

local task = asyncio.create_task(function ()
    asyncio.await(Mota.ShowTutorial("Map01Menu"))
    asyncio.await(Mota.ShowTutorial("Map01Dialogue"))
    asyncio.await(Dialogue.ShowMessage("Guide", "Ready to continue."))
end)
```

`await` renvoie le résultat final de l’opération ; si l’opération est annulée, la tâche se termine sans exécuter l’instruction suivante. Appelez `asyncio.cancel_task(task)` pour n’arrêter que cette tâche, tandis que l’opération partagée et ses autres tâches en attente restent actives. La fin et l’annulation d’une tâche exécutent le nettoyage Lua `__close`.

Consultez [AsyncOperation](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Événements et racine du module.md#asyncoperation>) pour l’API des opérations et [Runtime Lua et modules](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#mises-à-jour-des-opérations-asynchrones>) pour l’initialisation avec un point d’entrée personnalisé.

Pour les lectures volumineuses, `asyncio.start_file_batch(specs)` lit des fichiers indépendants en parallèle et les livre dans l’ordre du manifeste. `asyncio.file_worker_count()` renvoie la limite par défaut du processus pour les lectures de fichiers en parallèle, fondée sur les processeurs logiques disponibles ; un lot utilise au plus ce nombre de workers et au plus un par fichier (WebGL utilise un seul worker coopératif). Sur les hôtes natifs, la décompression des archives, les contrôles d’intégrité et l’analyse des données utilisent le [budget CPU d’arrière-plan partagé](<../Développement C++ natif/Compilation et organisation des modules.md#composition-du-système-exécution-multi-thread-et-cellsize>).

- **Spécifications :** Donnez à chaque spécification une `category` unique et une `root`. Pour un parcours de répertoire, définissez `suffix` (et éventuellement `excludeSuffix` ou `recursive = true`) ; pour un fichier unique, définissez `file` sur un chemin relatif sous `root`, sans options de parcours. Les racines logiques `Data/...` lisent les données empaquetées — y compris l’équivalent chiffré d’un fichier `.json` — tandis que les autres racines utilisent le système de fichiers physique. Une entrée requise manquante fait échouer le job.
- **Interrogation et annulation :** `asyncio.poll_file_batch(job, maxItems?, waitForItem?)` renvoie la progression, les éléments ordonnés et tout échec structuré, par défaut un seul élément sans attente. Passez un `maxItems` positif et `true` pour attendre le prochain élément ordonné ou un état terminal, ou passez `0` pour inspecter la progression sans collecter d’éléments ; utilisez des interrogations non bloquantes pendant les mises à jour de chaque image. Appelez `asyncio.cancel_file_batch(job)` pour annuler le job.
- **États du job :** Comparez `state` aux constantes `asyncio` `FILE_BATCH_SCANNING` (`"scanning"`), `FILE_BATCH_RUNNING` (`"running"`), `FILE_BATCH_COMPLETED` (`"completed"`), `FILE_BATCH_CANCELLING` (`"cancelling"`), `FILE_BATCH_CANCELLED` (`"cancelled"`) et `FILE_BATCH_FAILED` (`"failed"`). Completed, cancelled et failed sont des états terminaux du job ; les conversions de données livrées suivent leur propre contrat d’avancement par pas, décrit ci-dessous.
- **Erreurs de lecture :** Si un fichier requis manque pendant l’analyse, `error.operation` vaut `"scan"`. Si le fichier disparaît après l’analyse et ne peut pas être ouvert, l’opération vaut `"open"` et `error.code` porte le code d’erreur système. Les erreurs d’entrée-sortie et les écarts de taille détectés pendant la lecture utilisent `"read"`. L’annulation écarte les lectures partielles et conserve toute erreur déjà enregistrée.
- **Décodage par les workers (`parseData`) :** Définissez `parseData = true` pour décoder chaque fichier correspondant, ou passez un tableau de chemins logiques relatifs à `root` (avec des séparateurs `/`, par exemple `{ "spells/fire.anim.json" }`) pour ne décoder que ces correspondances et renvoyer les octets bruts pour le reste. Les noms de fichiers ou suffixes sélectionnés doivent toujours se terminer par `.json` ou `.ldc` ; un chemin logique `.json` correspond aussi à son homologue chiffré `.ldc`. Les workers décodent le JSON ou le LDC binaire (en signalant les échecs de décodage avec `operation = "parse"`), et l’interrogation renvoie un `FileBatchDataConversion` dont `contentBytes` donne le nombre d’octets de la charge utile décodée avant sa conversion en valeurs Lua. Définissez `dataLayout = "worldTerrain"` (utilisé par le constructeur de carte du monde par défaut) pour conserver les grilles de cellules dans des descripteurs de terrain natifs, ou `dataLayout = "mapDisplayName"` pour ne publier que le titre brut de la carte ou du monde (une chaîne vide pour une carte sans nom) ; sans `dataLayout`, les données complètes sont renvoyées par la conversion incrémentale habituelle.
- **Conversion incrémentale :** Faites avancer un `FileBatchDataConversion` sur le thread logique Lua avec `asyncio.step_file_batch_data(conversion, maxNodes, maxMilliseconds)` en utilisant des budgets positifs. Cette fonction renvoie `completed, processed, data` (en livrant `data` une seule fois à la fin). Conformément à `Engine.loadData`, les tableaux portent leur longueur logique dans `n`, le null racine devient `nil`, les emplacements null des tableaux sont des clés absentes et les champs null des objets conservent `cjson.null`.
- **Durée de vie d’une conversion :** Appelez `asyncio.clear_file_batch_data` pour libérer une conversion de manière idempotente ; l’annulation, le ramasse-miettes et l’arrêt l’invalident également. Les conversions ne peuvent pas traverser les VM Lua ni les threads.
- **Octets bruts (`parseData` omis, `false` ou sans correspondance) :** `item.content` contient les octets d’origine du fichier, y compris l’en-tête LDC et la charge utile encodée. Transmettez-les à `Engine.decodeData` si nécessaire (les caches Blueprint conservent ces octets pour un décodage différé).

## Mesure du temps et diagnostic mémoire

`perfCounter()` renvoie un horodatage monotone haute résolution, en secondes. `processMemoryMB()` renvoie la mémoire actuelle du processus en Mio ; utilisez `asizeof` pour mesurer un graphe de valeurs détenu plutôt que la mémoire de l’ensemble du processus.
