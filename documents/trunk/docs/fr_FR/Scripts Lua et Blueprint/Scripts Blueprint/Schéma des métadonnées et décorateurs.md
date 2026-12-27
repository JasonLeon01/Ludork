# Schéma des métadonnées et décorateurs

`_METADATA` est le schéma de données pures qui décrit les champs de Blueprint, les signatures de fonctions, les contrôles de l’éditeur et les protocoles d’exécution des types Lua et C++. Chaque fichier de métadonnées doit renvoyer une table de données pures nommée `_METADATA`.

```lua
local _METADATA = {
    SoundFilter = {
        moduleReturn = true,
        attrs = {
            "volume",
        },
        volume = {
            type = "float",
            default = 1.0,
        },
        apply = {
            type = "function",
            parameters = {
                "self",
                "source",
                self = { "Source.SoundFilter", "SoundFilter" },
                source = { "Engine", "SoundSource" },
            },
            default = { [1] = "self" },
            ["return"] = {},
            Pure = false,
        },
    },
}

return _METADATA
```

## Types et champs

Chaque table de type liste ses champs modifiables dans un tableau `attrs` ordonné ; l’ordre des clés de la table n’a pas d’importance. Chaque champ exige un `type` et n’affiche une valeur ordinaire que lorsque le Blueprint en stocke déjà une ou que les métadonnées fournissent un `default`.

- **Primitifs** : `bool`, `int`, `float`, `string`, `function`, `event`, `any` et `Pair`.
- **Types SFML et Core** : Les valeurs SFML utilisent le préfixe `sf.`. Les types Core et Lua utilisent `{ "Module", "Type" }`, avec `[]` sur le second élément pour les tableaux.
- **Conteneurs récursifs** : `T[]` est une liste de longueur variable, `Dict[string, T]` est un dictionnaire à clés de chaînes et `Tuple[T1, T2, ...]` est un tableau hétérogène de longueur fixe (par exemple `Dict[string, Tuple[string, any]]`, `Dict[string, int[]]` ou `int[][]`).
- **Contrôles composites**. Le type du champ détermine le contrôle. Les vecteurs et les couleurs ont des contrôles dédiés, et `Pair` permet de modifier deux nombres ensemble. Pour un tuple hétérogène, utilisez `Tuple`. `RectRangeVars` ajoute la sélection d’une zone de texture à `sf.IntRect`.

Les jetons `Dict[...]` et `Tuple[...]`, écrits avec une majuscule, décrivent des schémas de métadonnées, et non des constructeurs pour les conteneurs runtime `dict` et `tuple` en minuscules de Standard. Les valeurs par défaut des métadonnées doivent être des données pures convertibles en JSON, sous forme de tables Lua ordinaires plutôt que de valeurs natives `list`, `tuple` ou `dict`. Les broches du runtime qui acceptent des conteneurs natifs doivent déclarer leur type qualifié (comme `{ "_G", "list" }`) ou l’inclure dans une union ; les broches `T[]` acceptent les tableaux Lua et exigent un nœud de conversion explicite pour une `list` native.

Le schéma déclaré gouverne toujours la forme de sérialisation, même pour les conteneurs vides : `Dict` se sérialise en objet JSON, tandis que les listes et `Tuple` se sérialisent en tableaux JSON. Utilisez un type récursif explicite chaque fois qu’une forme est connue. Les appels du runtime doivent fournir les types déclarés ; voir [Frontières des valeurs du runtime](<../../Développement C++ natif/Frontières des valeurs du runtime.md>) pour les règles de conversion.

### Littéraux de valeur et entrées non définies

- Un champ `string` conserve le texte littéral tel quel, y compris `"nil"`. Les chaînes imbriquées dans des conteneurs enregistrés restent littérales.
- Les expressions portant sur la valeur complète sont évaluées une seule fois : `nil` dans une expression `any` donne donc le `nil` de Lua.
- Les entrées de nœud non définies s’enregistrent comme `null` JSON et se rabattent sur la valeur par défaut déclarée lorsqu’elle existe. Les éditeurs de valeurs JSON acceptent `null` directement ; effacer une expression de fonction la laisse non définie.
- Une entrée `any` s’édite comme du texte : à la perte du focus, un texte qui s’analyse comme un littéral JSON (comme un nombre) s’enregistre comme ce littéral, tandis que tout autre texte s’enregistre comme une chaîne d’expression.

### Entrées de nœud en texte brut

**Convertir en champs texte brut** contourne les sélecteurs et les contrôles numériques de l’éditeur tout en imposant le même schéma :

| Type de schéma | Entrée texte brut acceptée |
|---|---|
| `string`, `file` | Conserve tout le texte tel quel, y compris les espaces, une entrée vide et `null`. |
| `int` | Entier signé sur 64 bits, sans partie fractionnaire. Une entrée vide est non définie. |
| `float`, `double`, `number` | Nombre fini utilisant `.` comme séparateur décimal. Une entrée vide est non définie. |
| `bool` | `true` ou `false`. Une entrée vide est non définie. |
| Vecteurs, `Pair` | Tableau JSON de composantes valide (par exemple `[1, 2]`). Une entrée vide est non définie. |
| `sf.Color` | Tableau JSON de quatre entiers dans `0..255`. Une entrée vide est non définie. |
| `sf.FloatRect` | Tableau JSON de quatre nombres. Une entrée vide est non définie. |
| `sf.IntRect` | Tableau JSON imbriqué, comme `[[0, 0, 32, 32]]`. Une entrée vide est non définie. |
| Conteneurs et unions | JSON valide ; les unions utilisent l’enveloppe `$type`/`$value` déclarée, y compris à l’intérieur des conteneurs. Une entrée vide est non définie. |
| `any` | Conversion standard JSON ou expression, qui préserve le texte vide et les chaînes JSON entre guillemets ; saisissez `null` pour laisser non défini. |
| Fonctions, événements, objets | Sémantique standard des expressions du runtime et des références d’objets. |

Un texte brut invalide est conservé comme brouillon de la session de l’éditeur et n’est jamais enregistré comme valeur de paramètre. Il bloque l’enregistrement et le retour aux entrées typées tant qu’il n’est pas corrigé. Le mode texte brut et les brouillons sont locaux à la fenêtre et ne modifient ni les métadonnées ni le JSON du Blueprint.

## Déclarations d’attributs de Blueprint

Un document JSON de Blueprint stocke les valeurs d’attributs dans `attrs` et déclare les champs introduits par ce Blueprint dans l’objet `attrDefs` situé au même niveau. Omettez `attrDefs` lorsque le Blueprint n’introduit aucun nouveau champ. Chaque entrée exige un `type` utilisant le même schéma primitif, qualifié, d’énumération ou récursif que les métadonnées ; les champs `file` peuvent aussi déclarer `base` pour restreindre le sélecteur de ressources, tout en stockant un chemin `/Game/Assets/...` complet.

```json
{
  "attrDefs": {
    "rewardCount": { "type": "int" },
    "stairChoice": { "type": { "enum": "Enums.StairDirection" } },
    "offsets": { "type": { "list": "sf.Vector2i" } },
    "icon": { "type": "file", "base": "Images" }
  },
  "attrs": {
    "rewardCount": 3,
    "stairChoice": "Up",
    "offsets": [[0, 1]],
    "icon": ""
  }
}
```

Une entrée `attrDefs` ne contient que `type` et, facultativement, `base` pour les fichiers ; les valeurs et les valeurs par défaut initiales appartiennent à `attrs`. Une déclaration peut omettre la valeur, et l’éditeur comme le runtime préservent son type déclaré au lieu d’en déduire un à partir de la valeur.

- **Héritage** : Résolvez les déclarations à partir des métadonnées Lua/natives, du Mixin de script actif et des Blueprints ancêtres avant d’ajouter les `attrDefs` locaux. Un enfant hérite à la fois du type et de la valeur par défaut : il peut remplacer la valeur dans `attrs`, mais ne doit pas répéter ni modifier une déclaration héritée dans `attrDefs`. Les noms locaux ne doivent pas entrer en collision avec des champs, des méthodes ou des noms réservés du runtime existants (par exemple, `speed` ou le `needKeyCount` d’un Mixin est une surcharge de valeur, pas une nouvelle déclaration).
- **Validation stricte** : Chaque attribut enregistré et chaque membre d’enregistrement typé imbriqué doit être déclaré et correspondre à son schéma. Les champs inconnus, les définitions manquantes, les schémas invalides et les déclarations en conflit font échouer le chargement en indiquant le chemin du Blueprint et le nom du champ ; ni l’éditeur ni le runtime ne déduisent les déclarations manquantes et ne convertissent les anciennes formes non typées.
- **Autres ressources de graphe** : Les entrées `BPClassVarChanged` des cartes ne stockent que des valeurs et sont validées selon le schéma hérité de la classe de l’acteur. Les fonctions communes qui n’existent que sous forme de graphe et les graphes membres des données générales n’ont pas de déclarations de classe.

## Composants nommés des acteurs

Un Blueprint d’acteur stocke ses propres variables dans `attrs`. La [liste des composants](<../../Guide de l’éditeur/Composants d’acteur/Vue d’ensemble.md#configuration>) enregistre les déclarations locales dans l’ordre, dans le tableau `components` au même niveau. Cet extrait définit un émetteur nommé `Smoke`.

```json
{
  "attrs": { "visible": true },
  "components": [
    {
      "name": "Smoke",
      "type": "Engine.EmitterComponent",
      "attrs": { "resource": "Smoke", "offset": [0, 8] }
    }
  ]
}
```

Chaque entrée comporte exactement `name`, `type` et l’objet `attrs`. Le nom tient compte de la casse. Il doit être non vide, sans caractère de contrôle ni espace en début ou fin, et unique parmi les composants hérités et locaux. Utilisez le nom complet du module et du type d’une classe dérivée de `Engine.Component`. Ses métadonnées définissent les champs admis et leurs valeurs par défaut. Pour conserver toutes ces valeurs, utilisez `"attrs": {}`.

Les membres appartiennent au composant nommé. Par exemple, `material` sur un `Engine.InstancedSpriteComponent` est indépendant du champ `attrs.material` de l’acteur. Régler le matériau du composant sur `""` sélectionne le matériau par défaut. La valeur explicite `"instances":[]` remplace la liste héritée par une liste vide.

Omettre un membre conserve sa valeur héritée. Si son type admet une valeur nulle, `null` l’efface explicitement. L’export préserve ces valeurs, même au milieu ou à la fin d’un tableau ou d’un tuple. Une union exige toujours l’enveloppe avec `$type` et `$value`.

Un Blueprint enfant conserve l’ordre des composants hérités puis ajoute les siens. Pour changer uniquement le décalage de `Smoke`, placez `"componentOverrides": {"Smoke": {"offset": [0, 12]}}` à la racine du Blueprint enfant. Pour un seul acteur placé, ajoutez ce même champ dans `BPClassVarChanged[tagDeCarte]` sur la carte. Seuls les membres déclarés de composants existants acceptent des surcharges. Les noms inconnus, les doublons et les types de membres incorrects font échouer la validation. Les noms `components` et `componentOverrides` sont réservés et ne peuvent pas servir de noms de variables de Blueprint.

Une classe d’acteur peut déclarer des composants par défaut héritables dans `Meta.Components` au niveau de la classe. Voici les métadonnées de l’affichage des dégâts de la classe `Enemy` de Tour magique. Le nom final apparaît deux fois car le dernier segment désigne le type exporté par le module qui le précède.

```lua
Meta = {
    Components = {
        {
            name = "DamageText",
            type = "Source.Components.ChildActorComponent.ChildActorComponent",
            attrs = { className = "Source.MapActors.EnemyDamageText" }
        }
    }
}
```

Pour un composant Lua, déclarez ses membres modifiables dans les métadonnées `attrs` de son type. La méthode `init(values)` reçoit la configuration résolue de l’instance. Ses affectations explicites ont priorité, y compris celles de propriétés natives ou d’une valeur `nil`. Le moteur complète les membres que le constructeur n’a pas renseignés. Avec `init()` sans paramètre, il applique la configuration après la construction.

Le moteur définit séparément le nom `name`, en lecture seule. Les champs privés commençant par `_`, les champs de `InvalidVars` et les champs en lecture seule ne sont pas configurables dans `attrs` ou `componentOverrides`. Un membre `BlueprintOnly` peut être configuré dans le Blueprint mais ne peut pas être surchargé sur un acteur placé.

Pour limiter un type à un composant par acteur, définissez `Meta.UniqueComponent = true` sur la classe du composant. Le contrôle tient compte des composants hérités et des classes dérivées du type marqué. Les autres types acceptent plusieurs instances nommées.

Une classe Lua dérivée d’un Blueprint d’acteur hérite de ses composants nommés et de leurs surcharges. Si deux classes de base partagent un ancêtre, les composants de cet ancêtre n’apparaissent qu’une fois.

## Schémas d’énumération

Un schéma d’énumération référence un module sous `Scripts/Enums` dont la source contient une table de littéraux scalaires et son annotation EmmyLua (voir [Modules d’énumération](<../Runtime Lua et modules.md#modules-dénumération>)). Référencez-le par son chemin `require` dans n’importe quel schéma de champ, de paramètre, de retour ou de conteneur/union imbriqué :

```lua
stairDirection = {
    type = { enum = "Enums.StairDirection" },
    default = "None",
}
```

### Module source et règles de type scalaire

- **Syntaxe autorisée** : Un module d’énumération peut renvoyer directement une table littérale, ou affecter une table littérale locale et renvoyer cette variable. Les commentaires, les annotations, les points-virgules facultatifs et une paire de parenthèses autour d’un littéral scalaire sont autorisés. Les appels de fonction (y compris `require`), les calculs, les mutations de table, les autres variables renvoyées et les instructions supplémentaires sont rejetés.
- **Clés et catégories de valeurs** : Les clés doivent être des chaînes non vides, et toutes les valeurs doivent partager une même catégorie : chaînes, booléens ou nombres finis. Sans `valueType`, une table entièrement composée d’entiers se résout en `int`, tandis que tout littéral à virgule flottante (y compris `1.0`) se résout en `float`.
- **`valueType` explicite** : Le `valueType` facultatif (`"string"`, `"bool"`, `"int"` ou `"float"`, par exemple `{ enum = "Enums.GeneralData.Item", valueType = "string" }`) autorise les tables d’énumération vides et fixe le type scalaire à l’avance. Les constantes non vides doivent y correspondre (les littéraux entiers sont acceptés pour un `float` explicite). Un module vide sans `valueType`, une constante incompatible, une propriété de schéma inconnue ou un module manquant font échouer la validation, y compris à l’intérieur de conteneurs imbriqués. `valueType` ne contraint que le type scalaire, pas l’appartenance à la liste d’options courante.

### Sélecteur, valeurs par défaut et résolution en direct

Le sélecteur de l’éditeur liste les clés dans l’ordre de déclaration et enregistre directement la valeur scalaire sous-jacente — et non le nom de la clé ni une expression Lua — sans exiger `Meta.DropBox`. Pour des valeurs égales, la première clé correspondante s’affiche. Les valeurs absentes de la table courante restent enregistrées avec un message de valeur inconnue et sont valides si leur type scalaire correspond ; les énumérations n’imposent aucun contrôle d’appartenance au runtime.

- **Valeurs par défaut** : Un `default` explicite est prioritaire comme valeur scalaire. Sans lui, les nouvelles entrées de nœud et les éléments de conteneur utilisent la première option, ou la valeur par défaut du type scalaire (`""`, `false` ou `0`) lorsque l’énumération est vide. Un attribut sans valeur par défaut reste purement schématique jusqu’à ce qu’une valeur soit enregistrée. Les sélecteurs d’énumération de chaînes incluent **— Aucun —** (qui stocke `""`), tandis que les valeurs non vides inconnues restent visibles et préservées.
- **Énumérations ordinaires** : L’éditeur relit le fichier source chaque fois que le champ s’affiche ou que le sélecteur s’ouvre (y compris après que la fenêtre a retrouvé le focus), sans exécuter les modules de gameplay.
- **Énumérations gérées par le projet** : L’éditeur résout quatre énumérations `valueType = "string"` directement à partir du catalogue du projet en direct (y compris les modifications non enregistrées), avant la génération des sources :

| Énumération gérée | Sélectionne |
|---|---|
| `Enums.GeneralDataKey` | Les clés de types de données générales |
| `Enums.GeneralData.<TypeName>` | Les membres d’un type de données générales |
| `Enums.Animation` | Les clés d’animation |
| `Enums.Particle` | Les clés de particule |

Un module géré supprimé fait échouer la validation même si un ancien fichier généré existe sur le disque. Une énumération invalide signale le chemin de son module et préserve la valeur courante.

### Dictionnaires à clés d’énumération et texte brut

Les schémas de dictionnaire peuvent déclarer une clé d’énumération de chaînes indépendamment de leur schéma de valeur :

```lua
type = {
    dict = "int",
    key = { enum = "Enums.GeneralData.Item", valueType = "string" },
}
```

- Omettre `key` utilise des clés de chaînes ordinaires. Un `key` explicite doit être `"string"` ou une énumération déclarant `valueType = "string"` ; les clés numériques, booléennes, de conteneur et les clés d’énumération non typées sont rejetées.
- Les valeurs utilisent leur propre schéma récursif, et le JSON se sérialise en un objet dont les clés sont les chaînes scalaires sélectionnées.
- L’ajout d’une ligne à clé d’énumération attend une clé non vide et unique avant de mettre à jour les données enregistrées ; les clés en double sont rejetées. `DictKeyMeta` affine des contrôles de clé sans rapport avec l’énumération, sans remplacer le type de clé déclaré.
- **Mode texte brut et connexions** : **Convertir en champs texte brut** édite la valeur scalaire sous-jacente (par exemple, saisissez le nombre pour une énumération d’entiers). Le schéma préserve l’identité d’énumération, y compris dans le descripteur `$type` d’une union, tandis que la valeur stockée est le scalaire. Les [connexions typées](<Flux d’exécution, événements et variables.md#connexions-typées>) vérifient la compatibilité à l’aide de ce type scalaire sous-jacent.

Les énumérations natives et les tables de constantes marquées génèrent des modules équivalents tels que `Enums.Engine.Direction`, `Enums.GlobalCore.WeatherType` et `Enums.sf.Keyboard.Scan` ; voir [Modules d’énumération générés](<../../Développement C++ natif/Métadonnées générées et stubs.md#modules-dénumération-générés>).

## Schémas d’union et littéraux stockés

Une union déclare ses branches autorisées sous la forme `{ union = { T1, T2 } }` (affichée `Union[T1, T2]`) et se compose avec `{ list = T }`, `{ dict = T }` et `{ tuple = { T1, T2 } }` — les formes structurées de `T[]`, `Dict[string, T]` et `Tuple[...]`.

Une valeur par défaut déclarée choisit la branche et la valeur initiales. Sinon, un nouveau nœud sélectionne la première branche dotée d’une valeur par défaut littérale valide ; les branches qui n’en ont pas restent non définies. Changer de branche réinitialise la valeur à la valeur par défaut de la nouvelle branche.

```lua
type = { union = { "sf.Vector2f", "sf.Vector2u", "nil" } },
default = { ["$type"] = "sf.Vector2u", ["$value"] = { 64, 32 } },
```

Cela s’enregistre en JSON sous la forme `{ "$type": "sf.Vector2u", "$value": [64, 32] }`. `$type` identifie la branche par son nom qualifié ou son schéma de conteneur récursif (comme `{ "list": "sf.Vector2u" }`), ce qui distingue les types dont les formes JSON sont identiques.

Un `nil` explicite se sérialise en `{ "$type": "nil", "$value": null }` en JSON et en `{ ["$type"] = "nil" }` dans les métadonnées Lua, ce qui est distinct d’une valeur non définie (qui se rabat sur les valeurs par défaut). N’utilisez l’enveloppe `$type`/`$value` que là où un schéma déclare une union, y compris les unions imbriquées. Les appels du runtime reçoivent la valeur sans enveloppe ; les valeurs invalides signalent le champ ou le paramètre concerné.

## Héritage

`bases` est un tableau ordonné de bases de métadonnées directes, écrit sous la forme `{ "Module", "Type" }`. Ne listez que les bases qui participent à l’héritage des champs dans l’éditeur. Les métadonnées de Mixin de script ne peuvent pas déclarer `bases`.

Lorsqu’un module Lua renvoie directement sa classe, définissez `moduleReturn = true` dans la table de métadonnées de cette classe et ne gardez qu’un seul type dans le fichier de métadonnées. Les sélecteurs de classe et les nouveaux parents de Blueprint utilisent alors le chemin du module (comme `Source.MapActors.Enemy`). Une classe exposée comme membre nommé omet `moduleReturn` et utilise sa référence complète (comme `Engine.Actor`). Les références de type des métadonnées — y compris `bases`, les champs et les broches de nœud — utilisent toujours la paire explicite `{ "Module", "Type" }` (par exemple `{ "Source.MapActors.Enemy", "Enemy" }`).

## Fonctions et événements

`parameters` et `["return"]` combinent un tableau de noms ordonné avec des entrées associant nom et type. Le tableau facultatif `default` s’aligne par indice sur `parameters`. `Pure` est explicite, tandis que `ExecSplit`, `Latent`, `LoopNode` et `type = "event"` déclarent le protocole d’exécution du runtime de graphe.

- **Méthodes d’instance** : Chaque méthode d’instance ordinaire déclare `"self"` comme premier paramètre, avec la référence explicite `{ "Module", "Type" }` de la classe propriétaire et `default[1] = "self"` (par exemple `{ "Source.Scenes.SceneMap", "Scene" }`). Sa broche de receveur est visible dans tous les contextes de Blueprint ; voir [Receveurs des méthodes d’instance](<Flux d’exécution, événements et variables.md#receveurs-des-méthodes-dinstance>). Comptez l’emplacement du receveur lorsque vous indexez les valeurs par défaut et les paramètres enregistrés. Les fonctions statiques et les événements omettent `"self"`. Les signatures d’appel Lua avec deux-points et les déclarations de méthodes natives conservent leurs listes d’arguments normales.
- **Ordre des broches et retours** : La partie tableau définit l’ordre des broches et les clés de chaînes définissent leurs types. Un emplacement `nil` dans `default` signifie l’absence de valeur par défaut. Un type `nil` nommé dans `["return"]` crée une broche de sortie, tandis qu’un `["return"] = {}` vide ne déclare aucune sortie. Seul `Pure = true` supprime les broches d’exécution.
- **Valeurs par défaut laissées non définies** : Utilisez `defaultUnset = { "parameterName" }` lorsque la valeur initiale d’un paramètre doit rester `nil` au lieu de recevoir un littéral généré par l’éditeur (par exemple, `Scene.recordActorPosition` définit `defaultUnset = { "position" }` pour que la valeur par défaut soit la position courante de l’acteur). Les noms figurant dans `defaultUnset` ne sont pas affectés par les décalages d’indice du receveur.

Une fonction statique ne déclare que ses propres arguments :

```lua
calculate = {
    type = "function",
    parameters = {
        "value",
        "clamp",
        value = "float",
        clamp = "bool",
    },
    default = {
        nil,
        true,
    },
    ["return"] = {
        "result",
        result = "float",
    },
    Pure = true,
}
```

## Déclarations d’exécution

- **`ExecSplit`** : Ordonne les sorties d’exécution et les fait correspondre aux valeurs de retour du runtime, par exemple `ExecSplit = { "success", "fail", success = true, fail = false }`.
- **`Latent = true`** : Marque la suspension du graphe. `LatentStates`, ordonné, fait correspondre les sorties de reprise aux valeurs d’étape, et le type de retour doit être `{ "Engine", "AsyncOperation" }`. Voir [Sémantique d’exécution](<Flux d’exécution, événements et variables.md#sémantique-dexécution>).
- **`Loop = true`** : Marque un nœud de boucle ; `LoopNode = "ForEach"` ou `"ForLoop"` sélectionne le protocole d’itération du runtime.
- **`type = "event"`** : Crée un nœud d’entrée d’événement avec le même format de paramètres et de retours. Sans `ExecSplit` explicite, l’événement reçoit `ExecSplit = { "default", default = "nil" }` (la chaîne `"nil"` est le jeton de métadonnées de la branche par défaut).

> **Important :** Les déclarations d’exécution sont des contrats avec le runtime de graphe. L’implémentation Lua ou C++ doit renvoyer les valeurs de répartition déclarées, reprendre les états latents déclarés ou piloter le protocole de boucle déclaré.

## Noms d’éditeur et décorateurs

Les libellés de l’éditeur pour les types, les champs, les fonctions, les événements, les broches et les variables de Blueprint sont déduits automatiquement de leurs identifiants (par exemple, `textureRect` s’affiche **Texture Rect**). Les clés de métadonnées, les noms de membres du runtime et les noms de Blueprint enregistrés restent inchangés.

Ne déclarez pas `DisplayName`, `DisplayDesc`, `VariableDisplayNames`, `VariableDisplayDescs`, `ParameterDisplayNames` ou `ParameterDisplayDescs` sur les membres ordinaires ; l’éditeur n’évalue jamais `LOC(...)` ni d’autres expressions pour déduire les libellés ou les descriptions du schéma. La seule exception concerne les nœuds d’opérateur tels que `ADD` et `IADD`, qui peuvent déclarer un `Meta.DisplayName` littéral (comme `+` ou `+=`) sans `LOC(...)` et sans `DisplayDesc` par défaut.

`Meta` fournit la sémantique d’éditeur qui ne peut pas être déduite du type déclaré : `DropBox`, `PathVars`, `PathRoot`, `PathFilter`, `ProgressVars`, `SliderVars`, `RangeVars`, `MoveRouteVars`, `Transfer`, `BlueprintClassVars`, `CommonFunctionVars`, `ConfigVars`, `InstVar`, `InstVarValue`, `DictKeyMeta`, `ItemMeta`, `InvalidVars` et `RectRangeVars`. Préservez directement les noms de décorateurs et les données ordonnées ; ne les enveloppez pas dans des conteneurs `fields`, `nodes` ou `events` inventés.

### Sélecteurs de chemins de ressources et de données

| Décorateur | Comportement |
|---|---|
| `PathVars` | Racine du sélecteur. Pour les ressources du jeu, fournissez une racine logique complète comme `/Game/Assets/Sounds` ; le champ stocke le chemin logique complet. |
| `PathRoot = "Project"` | Sélectionne des fichiers du projet, comme les Mixins de script. |
| `PathRoot = "Data"` | Sélectionne des fichiers sous un répertoire `PathVars` relatif au projet (comme `Data/Subtitles`) et stocke le chemin `Data/...` complet. Les références doivent rester à l’intérieur du répertoire du sélecteur, sans segments de remontée. |
| `PathFilter` | Filtre de motif de fichiers, par exemple `PathFilter = "*.json"`. |

Les métadonnées d’une fonction ciblent les paramètres par leur nom. L’entrée `material` de `Actor.setMaterial` reste une chaîne de caractères. Sa table `Meta` active le [sélecteur et l’aperçu de matériaux](<../../Guide de l’éditeur/Matériaux.md#créer-et-affecter>).

```lua
Meta = {
    PathRoot = { material = "Data" },
    PathVars = { material = "Data/Materials" },
    PathFilter = { material = "*.json" },
}
```

Pour une liste de chemins de ressources, `ItemMeta = { assets = { PathVars = "/Game/Assets" } }` fournit un sélecteur par élément du paramètre `assets`. Utilisez `BlueprintClassVars = { "bpPath" }` pour une entrée de classe d’acteur. L’[aperçu des ressources](<../../Guide de l’éditeur/Blueprints, fonctions communes et acteurs.md#aperçu-des-ressources>) conserve la référence complète. Lors de l’enregistrement normal et de l’exportation, l’éditeur vérifie que les entrées `PathVars` non vides respectent les règles des chemins de ressources ou de données, y compris en mode texte brut.

### Sélecteurs de variables de jeu (`InstVar` et `InstVarValue`)

- **`InstVar`** : Marque un champ ou un paramètre de chaîne comme nom de variable de jeu, en remplaçant la saisie de texte par un sélecteur avec recherche, alimenté par les déclarations courantes (y compris les modifications non enregistrées). Définissez `InstVar = true` pour tous les types, `InstVar = { types = { "int", "float" } }` pour restreindre aux types de métadonnées listés, ou `InstVar = { "valueName" }` dans les métadonnées de fonction pour cibler des paramètres nommés.
- **`InstVarValue`** : Lie un champ ou un paramètre au type de la variable sélectionnée, afin qu’il adopte le contrôle d’éditeur de ce type. Indiquez le nom du champ voisin sous forme de chaîne (par exemple `InstVarValue = "openConditionName"`) ou une table de paramètres dans les métadonnées de fonction (par exemple `InstVarValue = { value = "valueName" }`). Cela n’affecte que les contrôles de l’éditeur ; les lectures et écritures du runtime utilisent la table réelle des variables de jeu.

```lua
openConditionName = {
    type = "string",
    Meta = {
        InstVar = {
            types = {
                "int",
                "float",
            },
        },
    },
}
openConditionVal = {
    type = "int",
    Meta = {
        InstVarValue = "openConditionName",
    },
}
```

### Décorateurs de conteneur et de contrôle

Les décorateurs de conteneur affinent les contrôles au niveau immédiat du conteneur, sans modifier le schéma ni la forme JSON :

- **`DictKeyMeta`** : Applique des décorateurs à chaque clé de chaîne.
- **`ItemMeta`** : Applique des décorateurs à chaque élément immédiat de liste ou valeur de dictionnaire. Lorsque l’élément est un `Tuple`, `ItemMeta.TupleMeta` fait correspondre les positions du tuple, indexées à partir de 1, à des décorateurs par emplacement.
- **`DropBox`** : Fournit des choix littéraux ordonnés dans une liste déroulante lorsqu’aucun module d’énumération partagé n’existe ; préférez un schéma d’énumération chaque fois que les choix appartiennent à une énumération.
- **`"$dictKey"`** : À l’intérieur du `TupleMeta` d’une valeur de dictionnaire, `InstVarValue = "$dictKey"` se résout vers la clé de dictionnaire de cette ligne. Ce nom est réservé et n’a aucun sens en dehors de cette ligne.
- **`InvalidVars`** : Liste les champs masqués de l’éditeur de propriétés du Blueprint et du sérialiseur.
- **`RectRangeVars`** associe un `sf.IntRect` à son image source. Indiquez `RectRangeVars = "texturePath"` sur un champ ou `RectRangeVars = { area = "filePath" }` dans les métadonnées d’une fonction pour lire le chemin depuis une autre entrée du même nœud.

```lua
afterBattleVarChanges = {
    type = "Dict[string, Tuple[string, any]]",
    default = {},
    Meta = {
        DictKeyMeta = {
            InstVar = {
                types = { "int", "float" },
            },
        },
        ItemMeta = {
            TupleMeta = {
                [1] = {
                    DropBox = { "=", "+", "-", "*", "/", "//", "%", "**" },
                },
                [2] = {
                    InstVarValue = "$dictKey",
                },
            },
        },
    },
}
```

Ce champ se stocke comme un objet JSON dont les valeurs sont des tableaux JSON à deux éléments. Le sélecteur de clé liste les variables de jeu `int` et `float` déclarées, l’élément 1 du tuple propose une liste déroulante d’opérateurs et l’élément 2 utilise l’éditeur numérique de la variable sélectionnée. Ces décorateurs ne contraignent que la création ; la table des variables de jeu du runtime n’impose pas le type déclaré.

## Règles de sécurité

Les métadonnées doivent être des données pures : les fonctions, les userdata, les threads, les cycles, les nombres non finis et les effets de bord sont interdits, et les valeurs par défaut doivent être convertibles en JSON. Les chaînes de métadonnées ne sont jamais évaluées pour produire des libellés ; la localisation au runtime et les valeurs d’options localisées sont des questions distinctes.

Les métadonnées Core sont générées à partir des annotations `BIND_*` — ne modifiez jamais à la main les métadonnées Core générées. Voir [Métadonnées générées et stubs](<../../Développement C++ natif/Métadonnées générées et stubs.md>).
