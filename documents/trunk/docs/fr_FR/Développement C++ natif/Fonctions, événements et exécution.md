# Fonctions, événements et exécution

Exposez les méthodes de classe C++, les fonctions libres groupées, les événements et les protocoles d’exécution Blueprint depuis une seule source de déclaration, dans une classe liée ou un en-tête public de fonctions libres.

## Lier des méthodes et des fonctions libres

`BIND_METHOD` expose une méthode de classe à Lua natif et à LuaLS, les méthodes logiquement publiques entrant par défaut dans les métadonnées Blueprint. `BIND_FUNCTION` expose une fonction libre selon ses règles établies de sélection pour les métadonnées. Ne déclarez `Pure = true` que lorsque le nœud Blueprint n’a ni entrée ni sortie d’exécution ; un type de retour non `void` n’implique pas la pureté.

```cpp
BIND_FUNCTION(name = "clampValue", Pure = true)
float clampValue(float value, float minimum, float maximum);
```

- **Racine du module ou chemins groupés :** Une fonction libre non groupée n’est exposée qu’à la racine du module (par exemple `Engine.clampValue`), selon la règle `name` de [Déclarer la classe](<Lier une classe.md#déclarer-la-classe>). Utilisez `BIND_FUNCTION_GROUP` lorsqu’une table de groupe est le propriétaire canonique.
- **Broches de retour et receveur `self` :** Les fonctions non `void` génèrent une sortie de métadonnées nommée `return`, tandis que les fonctions `void` génèrent une table de retour vide. Les méthodes d’instance ordinaires reçoivent une première entrée `self` visible et typée, dont la valeur par défaut est le propriétaire du graphe ; les méthodes statiques, les fonctions libres et les entrées d’événement enregistrées n’en reçoivent pas. Voir [Valeurs par défaut et types](<Métadonnées générées et stubs.md#valeurs-par-défaut-et-types>) pour l’alignement des paramètres et des valeurs par défaut.

## Schémas de signature réservés aux métadonnées

`metadata_parameters` associe les noms de paramètres métier aux schémas Blueprint, et `metadata_returns` associe les noms de broches de retour (un résultat ordinaire unique est nommé `return`). Aucune de ces options ne modifie la signature C++, la déclaration LuaLS ni la visibilité dans les métadonnées.

```cpp
BIND_METHOD(
    Pure = true,
    metadata_parameters = {direction = {enum = "Enums.Engine.Direction"}},
    metadata_returns = {return = {enum = "Enums.Engine.Direction"}})
int oppositeDirection(int direction) const;
```

Utilisez la syntaxe à accolades de l’annotation, y compris le jeton `return` sans guillemets ci-dessus — Bindgen émet automatiquement la clé Lua entre guillemets. Des noms de broche inconnus font échouer la génération. Comme le `self` d’instance est généré séparément, les noms redéfinis désignent directement les paramètres métier, sans décalage lié au receveur.

Les redéfinitions de propriétés utilisent `metadata_type`. Les schémas d’énumération récursifs se composent avec les conteneurs et les unions comme décrit dans [Schémas d’énumération](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#schémas-dénumération>).

## Affecter des groupes de fonctions

Commencez un en-tête ne contenant que des fonctions libres par `BIND_FUNCTION_GROUP` :

```cpp
BIND_FUNCTION_GROUP(name = "Manager")

BIND_FUNCTION(name = "playSE")
void playSE(const std::string &path);
```

Chaque fonction liée de cet en-tête s’enregistre uniquement sous la table de groupe déclarée dans Lua natif, les stubs LuaLS et les métadonnées Blueprint. Les fonctions non groupées restent à la racine du module.

## Déclarer le comportement d’exécution

Une méthode non pure utilise par défaut l’exécution ordinaire à flux unique et ne nécessite aucune annotation d’exécution :

```cpp
BIND_METHOD()
void refresh();
```

### Exécution à branchements (`outpins`)

Lorsqu’un résultat sélectionne une branche d’exécution nommée, listez les branches dans un bloc `outpins(...)` en ligne. Bindgen préserve l’ordre de déclaration :

```cpp
BIND_METHOD(outpins(default = nil))
void setCollisionEnabled(bool enabled);

BIND_METHOD(outpins(success = true, fail = false))
bool tryMove();
```

### Opérations latentes (`latent`)

Pour un travail latent, listez les états de reprise dans `latent(...)` et renvoyez `std::shared_ptr<AsyncOperation>` depuis `<Runtime/Async/AsyncOperation.hpp>` :

```cpp
BIND_METHOD(nonnull_return = true, latent(TimeUp = true),
            defaults = {nil, nil, {}, false},
            parameter_types = {float, function, any[], bool})
std::shared_ptr<AsyncOperation> addTimer(
    float interval,
    RuntimeIdentityPtr task = {},
    RuntimeValue::Array params = {},
    bool blocking = false);
```

Construisez les opérations latentes natives avec `AsyncOperation::create(poll?)`, publiez les états intermédiaires avec `emit`, et terminez-les avec `complete` ou `cancel`.

### Règles des options d’exécution

- **`defaults` et `outpins` :** `defaults` spécifie les valeurs par défaut des paramètres (également prises en charge sur les constructeurs et les fonctions libres) et n’a aucun rapport avec `outpins(default = nil)`. Les jetons en minuscules et les listes d’options entre accolades suivent [Référence des macros](<Référence des macros.md>).
- **Exclusions mutuelles :** `Pure = true` ne peut se combiner avec aucun protocole d’exécution. Une propriété adossée à un getter ne peut pas déclarer de protocole d’exécution, et son option singulière de premier niveau `default` définit la valeur par défaut de la propriété.
- **Boucles et événements :** `loop_node(ForEach)` en ligne déclare un nœud de boucle ; `BIND_REGISTER_EVENT()` autonome enregistre une entrée d’événement (un événement sans sorties explicites reçoit la valeur de branche par défaut `nil`).
- **Métadonnées en ligne uniquement :** Placez les options d’affichage, d’éditeur et d’exécution dans `BIND_METHOD(...)` ou l’annotation de fonction ou de propriété correspondante. Les marqueurs autonomes séparés de métadonnées, de pureté, de séparation d’exécution et de latence ne sont pas pris en charge.
- **Pointeurs partagés non nuls :** `nonnull_return = true` déclare qu’une méthode ou une fonction libre renvoie un `std::shared_ptr` non nul. Bindgen retire l’alternative `nil` externe de sa déclaration LuaLS et lève une erreur de liaison si le code natif renvoie null, sans changer le type C++ ni les broches d’exécution Blueprint.

> **Important :** Les annotations décrivent un protocole d’exécution mais ne l’implémentent pas. L’implémentation C++ et l’ordonnanceur du runtime doivent émettre chaque branche, état latent ou transition de boucle déclarés.

## Déclarer des callbacks stricts

Utilisez `ludork::runtime::StrictFunction<Return(Arguments...)>` depuis `<Runtime/StrictFunction.hpp>` pour imposer un nombre exact de valeurs de retour de callback : une signature non `void` exige exactement un résultat Lua, et `void` n’en exige aucun. Les valeurs de retour sont converties et validées par rapport au type déclaré.

```cpp
using Number = std::variant<std::int64_t, double>;
using Constraint = ludork::runtime::StrictFunction<Number(Number)>;

BIND_METHOD()
void setConstraint(Constraint constraint);
```

La validation s’applique aussi à l’intérieur des variants et des conteneurs. `nil` représente un callback vide. Les callbacks détenus par Lua conservent leur identité de fonction et restent liés à leur session d’origine, et les erreurs Lua ou les échecs de conversion se propagent à l’appelant. Voir [Références Lua et durée de vie de la session](<Frontières des valeurs du runtime.md#références-lua-et-durée-de-vie-de-la-session>) pour les règles de référence.
