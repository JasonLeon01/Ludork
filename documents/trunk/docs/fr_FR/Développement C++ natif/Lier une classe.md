# Lier une classe

Annotez une classe C++20 avec les macros `BIND_*` pour l’exposer de manière cohérente à Lua natif, aux déclarations LuaLS et au catalogue de métadonnées Blueprint.

## Déclarer la classe

```cpp
#pragma once
#include <CoreMinimal.hpp>

BIND_CLASS()
class Counter {
public:
  BIND_INIT()
  explicit Counter(int initial = 0);

  BIND_PROPERTY()
  int value = 0;

  BIND_METHOD(Pure = true)
  int getValue() const;

  BIND_METHOD()
  void add(int amount);
};
```

Les dépendances des en-têtes et les types de valeurs du runtime suivent [En-têtes Core et frontière du runtime](<Compilation et organisation des modules.md#en-têtes-core-et-frontière-runtime>). Placez la déclaration dans `include/Counter.hpp` du module et les définitions des membres dans `src/Counter.cpp` :

```cpp
#include "Counter.hpp"

Counter::Counter(int initial) : value(initial) {}

int Counter::getValue() const {
  return value;
}

void Counter::add(int amount) {
  value += amount;
}
```

CMake découvre `include/**/*.hpp` et `src/**/*.cpp`. Recompilez le module pour régénérer ses liaisons. Pour une classe `Counter` dans `Engine`, le code Lua appelle :

```lua
local Engine = require("Engine")
local Logging = require("Global.Utils.Logging")

local counter = Engine.Counter.new(4)
counter:add(3)
Logging.info(counter:getValue())
```

### Nommage, callbacks, héritage et visibilité des métadonnées

- **Visibilité à la racine du module :** La racine du module est le seul emplacement public du runtime pour la classe. Utilisez `name = "..."` sur `BIND_CLASS` pour choisir son identifiant racine Lua, et `BIND_METHOD(name = "...")` pour choisir un nom de méthode Lua (y compris sur les méthodes `metadata = false`).
- **Callbacks virtuels :** `BIND_CLASS(callbacks = true)` aiguille vers Lua les méthodes liées virtuelles non statiques de cette classe. Cette activation explicite n’est pas héritée, même si la redéfinition d’une méthode déjà sélectionnée par une classe de base reste active. Utilisez `BIND_METHOD(callback = false)` pour exclure une méthode de la classe actuelle sans supprimer un callback hérité. La sélection est indépendante des métadonnées et des événements ; les listes de chaînes et les callbacks de constructeur non virtuels ne sont pas pris en charge.
- **Bases de conversion :** Bindgen déduit les bases de conversion de la liste d’héritage C++. Passez `cast_bases = {"BaseA", "BaseB"}` sous forme de liste ordonnée de noms de types non vides (jamais une chaîne séparée par des virgules) pour ajouter des ancêtres ou fournir des bases lorsque `bind_bases = false`.
- **Bases enregistrées et `runtime_bases` :** Une base de conversion dotée d’un type Lua enregistré apporte aussi ses méthodes et propriétés natives, y compris sur les userdata renvoyés directement depuis le C++. Bindgen émet `BindBase` pour les bases enregistrées et `BindCast` pour les interfaces sans type Lua. `bind_bases = false` désactive la déduction à partir des bases déclarées sans masquer les membres des bases enregistrées fournies explicitement, tandis que `runtime_bases` contrôle la hiérarchie distincte de composition des classes Ludork.
- **Exclusion des métadonnées :** Chaque `BIND_METHOD` logiquement public entre par défaut dans les métadonnées de l’éditeur. Marquez les helpers internes ou les surcharges d’adaptation secondaires avec `metadata = false` afin qu’ils restent disponibles pour Lua natif et LuaLS sans générer de nœuds Blueprint supplémentaires :

```cpp
BIND_METHOD(metadata = false)
void _updateCache();
```

Les noms de méthode exposés dans les métadonnées Blueprint doivent être uniques au sein d’un type.

Pour un service qui expose uniquement des fonctions statiques, utilisez `BIND_CLASS(meta(StaticOnly = true))`. Ses fonctions restent disponibles dans les graphes et l’éditeur exclut le service des cibles de **Cast To**.

### Composants d’acteur

Pour créer un composant d’acteur, dérivez la classe liée de `Component`. Utilisez `BIND_CLASS(table_init = true)` pour initialiser les champs publics depuis une table. Pour autoriser une seule instance par acteur, écrivez `BIND_CLASS(table_init = true, meta(UniqueComponent = true))` comme dans `LightComponent`. La limite inclut les composants hérités et les types dérivés. Une classe réutilisable comme `EmitterComponent` omet `UniqueComponent`. Pour les données et les métadonnées Lua correspondantes, voir les [déclarations de composants](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#composants-nommés-des-acteurs>).

Pour fournir une capacité, faites hériter la classe de `Component` et des interfaces natives correspondantes, puis indiquez `Component` et chaque interface de capacité dans `LUDORK_CAST_DERIVED`. Par exemple, une lampe qui sert uniquement à éclairer la scène implémente `LightRenderSource` et renvoie la couleur, le rayon et le décalage local depuis `lightData()`, sans ajouter de cases occupées ni de tests de collision.

L’acteur recense ces interfaces à l’initialisation des composants. Il accepte une lumière, un affichage en surimpression (`OverlayRenderSource`), un lot d’instances (`InstanceRenderSource`) et plusieurs effets (`EffectRenderSource`) traités dans l’ordre des composants. Pour les sprites interactifs, `InstanceOccupancyProvider` fournit les limites et les modifications à l’index des cases, tandis que `InstanceCollisionProvider` fournit les limites de contact et vérifie la validité et la visibilité des instances. Conservez des identifiants et un ordre d’emplacements cohérents entre le rendu, l’occupation et les collisions d’instances.

Un composant peut fournir plusieurs capacités. Pour la lumière, la surimpression, le rendu des instances, leur occupation des cases et leurs collisions, chaque capacité ne peut avoir qu’un seul fournisseur. L’acteur vérifie les conflits avant de rattacher les composants. En cas de conflit, l’initialisation échoue et le message indique la capacité et les noms des deux composants.

En C++, recherchez un composant nommé avec `ludork::Cast<LightComponent>(actor.findComponentByName("Lantern"))` et vérifiez le pointeur avant de l’utiliser. Pour un contact avec un sprite, utilisez `hit.getComponent()` ou `hit.setComponent(group)` pour lire ou affecter le composant. Lua et les graphes Blueprint utilisent le champ `component`.

Si une sous-classe Lua affecte une valeur à une propriété native dans `init(values)`, cette valeur est prioritaire, même si elle correspond à la valeur par défaut en C++. Par exemple, après `self.lightRadius = 16`, le rayon reste à 16 et le moteur applique le décalage `lightOffset` configuré. Un appel tel que `Engine.LightComponent.init(self, { lightRadius = 62 })` suit la même règle pour chaque champ modifiable que le constructeur natif initialise à partir de la table. Avec un `init()` sans paramètre, le moteur applique toutes les valeurs configurées après la construction.

Si la liste configurée est `[A]` et que `init(values)` appelle seulement `self:addInstance(B)`, la liste finale est `[B]` et B conserve son identifiant. Pour obtenir `[A, B]`, appelez d’abord `Engine.InstancedSpriteComponent.init(self, values)`. L’appel à `clearInstances()` vide explicitement la liste, même si elle est initialement vide.

Dans un composant natif personnalisé, appelez la méthode protégée `markInitializerWrite("instances")` avec le nom de chaque membre effectivement modifié. Ignorez les lectures, les échecs et les opérations par lot sans cible. Si une initialisation ultérieure de la classe de base peut remplacer l’objet natif, passez une fonction de rappel `InitializerTransfer` en deuxième argument. Elle copie le membre et ses identifiants de l’ancien composant vers le nouveau lorsque l’initialiseur omet ce membre. Une valeur de remplacement explicite est prioritaire.

Utilisez `invalid_vars(...)` sur une classe pour masquer des champs hérités, ou `meta(ReadOnly = true)` sur une propriété pour empêcher sa configuration. Ces champs conservent leurs valeurs par défaut à la construction. Une propriété native sans accesseur en écriture prend la valeur fournie par son accesseur en lecture. Le moteur ignore l’affectation par défaut sauf si un type dérivé fournit un accesseur en écriture. Utilisez `meta(BlueprintOnly = true)` pour autoriser la configuration dans le Blueprint tout en interdisant sa redéfinition sur une instance de la carte.

## Déclarer des propriétés

`BIND_PROPERTY()` expose un membre de données d’instance. Les initialiseurs sûrs de type booléen, numérique, chaîne et `{}` deviennent automatiquement les valeurs par défaut des métadonnées. Pour des valeurs par défaut explicites, utilisez la syntaxe de données pures de l’annotation, et placez dans `meta(...)` la sémantique d’éditeur qui ne peut pas être déduite du type C++ :

```cpp
BIND_PROPERTY(
    default = {0.0, 0.0})
sf::Vector2f defaultOrigin{0.0f, 0.0f};
```

Les entrées positionnelles forment des tableaux et les entrées nommées forment des objets. Bindgen analyse directement cette syntaxe à accolades ; elle n’a donc pas besoin d’être une expression C++ valide. La même syntaxe singulière `default` s’applique aux propriétés adossées à un getter déclarées avec `BIND_METHOD(property = ...)`.

Les valeurs de données pures structurées dans `meta(...)` utilisent la même syntaxe à accolades imbriquables :

```cpp
BIND_PROPERTY(
    meta(Rely = {source = "autoSound", op = "!=", value = ""}))
float autoSoundInterval = 0.0f;

BIND_METHOD(defaults = {{}},
            meta(MoveRouteVars = {"route"}),
            outpins(default = nil))
void setRoute(
    const std::optional<std::vector<sf::Vector2i>>& route = {});
```

Utilisez `true` et `false` en minuscules. La syntaxe à accolades, le `nil` de protocole et le rejet du JSON entre guillemets sont détaillés dans [Référence des macros](<Référence des macros.md>).

### Noms affichés

Les propriétés et méthodes ordinaires ne déclarent pas `DisplayName` ni `DisplayDesc`. L’éditeur met en forme les identifiants automatiquement (`defaultOrigin` s’affiche `Default Origin` tandis que le nom C++ et Lua reste `defaultOrigin`). Un véritable alias d’opérateur peut déclarer un nom affiché littéral tel que `+`, mais ne doit pas utiliser `LOC(...)` ni description par défaut.

### Propriétés adossées à un getter

Un getter sans argument peut exposer une propriété calculée :

```cpp
BIND_METHOD(property = "volume", setter = "setVolume")
float getVolume() const;

void setVolume(float value);
```

Le type de retour du getter devient le type de la propriété, sauf si `type` le redéfinit. Cette déclaration expose une seule propriété et ne génère pas en plus des nœuds de getter et de setter.

Pour une propriété dont le getter renvoie un `std::shared_ptr<T>` stable, définissez `retain = true` afin que le propriétaire garde le wrapper Lua renvoyé en vie entre deux lectures lors des passages du ramasse-miettes, ce qui permet aux abonnements sur ses champs de persister. Le getter s’exécute tout de même à chaque lecture ; par exemple, `Actor.surfaceProperties` conserve un même objet partagé dans lequel le setter copie les valeurs fournies.

## Passer en revue les constructeurs et les exclusions

- **Constructeurs et propriétés statiques :** Marquez les constructeurs avec `BIND_INIT` (appelés sous la forme `.new(...)` en Lua), les valeurs de niveau classe avec `BIND_CLASS_PROPERTY` (stockage statique C++) et les valeurs de niveau module avec `BIND_MODULE_PROPERTY`. Laissez les déclarations non marquées pour les exclure des liaisons.
- **Écriture d’une propriété de module :** Pour acheminer les affectations Lua vers une fonction, ajoutez `setter = <fonction>` à `BIND_MODULE_PROPERTY` (par exemple, `BIND_MODULE_PROPERTY(name = "DefaultFont", setter = setDefaultFont)`). Déclarez cette fonction dans le même espace de noms que la variable ; elle reçoit la valeur convertie et doit mettre à jour la variable lue par Lua. Sans `setter`, Lua écrit directement dans la variable. Les propriétés en lecture seule ou mises en cache ne peuvent pas déclarer de `setter`.
- **Copie de valeur :** Un enregistrement complet marqué `copyable = true` obtient `copy()` et `deepcopy()` lorsque chaque membre possède une sémantique de valeur indépendante vérifiée. Les scalaires, chaînes, conteneurs et valeurs indépendantes imbriquées y sont éligibles ; les pointeurs, références Lua et ressources partagées ne deviennent pas copiables en profondeur du seul fait de `copyable`. Les copies natives complètes n’incluent l’état privé que lorsqu’une politique explicite de type complet établit que cela est sûr.

## Lier des énumérations à portée

Utilisez `BIND_ENUM` pour partager avec Lua un ensemble fixe de valeurs natives :

```cpp
BIND_ENUM()
enum class WeatherType {
  NONE = 0,
  RAIN = 1,
};
```

Bindgen expose `Module.WeatherType` et génère le module correspondant `Enums.Module.WeatherType` ; `name` choisit les deux noms. Les champs et signatures Blueprint utilisent `{ enum = "Enums.Module.WeatherType" }`, tandis que les appels Lua et les valeurs Blueprint enregistrées transportent les entiers sous-jacents. Ne dupliquez pas les énumérateurs comme propriétés de module. Voir [Modules d’énumération générés](<Métadonnées générées et stubs.md#modules-dénumération-générés>) pour les annotations, les stubs et les exigences des compilations croisées.

Une map `const` existante à clés chaînes et à valeurs numériques, chaînes ou booléennes peut aussi exporter une énumération scalaire sans définir d’`enum` C++ :

```cpp
BIND_MODULE_PROPERTY(enum = true)
extern const std::unordered_map<std::string, std::string> FocusDirection;
```

`Engine.FocusDirection` utilise cette forme, tandis qu’`Engine.Direction` est une énumération native liée. Les modules d’énumération générés appartiennent à la compilation : modifiez la déclaration ou la source de la map, puis recompilez.

Utilisez `metadata_type` lorsqu’une propriété scalaire doit afficher un sélecteur d’énumération dans l’éditeur sans changer son type C++ ou LuaLS :

```cpp
BIND_PROPERTY(metadata_type = {enum = "Enums.Engine.Direction"})
int direction = 0;
```

Le sélecteur enregistre la valeur de la constante référencée. Les redéfinitions de paramètres et de valeurs de retour suivent [Schémas de signature réservés aux métadonnées](<Fonctions, événements et exécution.md#schémas-de-signature-réservés-aux-métadonnées>).

## Lier des types imbriqués propres à un propriétaire

Une `struct` ou `enum` publique imbriquée utilise les mêmes marqueurs de liaison qu’une déclaration de premier niveau :

```cpp
class Owner {
public:
  BIND_CLASS()
  struct Data {
    BIND_PROPERTY()
    int value = 0;
  };
};
```

Le C++ nomme ce type `Owner::Data`, tandis que Lua l’expose sous `Module.Data` (ou sous `name`). Le propriétaire englobant n’a pas besoin d’être lié, mais le type imbriqué doit être publiquement accessible à travers chaque classe englobante. Lorsque vous utilisez une déclaration anticipée publique avec une définition qualifiée hors ligne, placez le marqueur de liaison sur la définition complète. Les types qui partagent un nom C++ court au sein du même module nécessitent des options Lua `name` distinctes.

## Contrats de conversion de valeur

Utilisez `BIND_CLASS(table_init = true)` pour initialiser un enregistrement fixe à partir d’une table Lua. Les propriétés modifiables fournies non `nil` utilisent leurs codecs déclarés, les champs absents ou `nil` conservent leurs valeurs C++ par défaut, et les instances natives existantes sont acceptées directement. Ajoutez `strict_fields = true` pour rejeter les champs inconnus et les clés qui ne sont pas des chaînes :

```cpp
BIND_CLASS(table_init = true, strict_fields = true)
struct Limits {
  BIND_PROPERTY()
  std::optional<double> minimum;

  BIND_PROPERTY()
  std::optional<double> maximum;
};
```

`strict_fields` ne transforme pas les champs optionnels en champs obligatoires.

Utilisez `BIND_CLASS(pure_data = true)` pour les conteneurs de valeurs récursifs tels que `RuntimeData` ; voir [Conversion des valeurs Lua](<Frontières des valeurs du runtime.md#conversion-des-valeurs-lua>) pour les valeurs acceptées et les règles de conversion des variants.

`pure_data`, `dynamic_value`, `opaque_identity` et `table_init` sont des modes de conversion mutuellement exclusifs. Voir [Valeurs par défaut et types](<Métadonnées générées et stubs.md#valeurs-par-défaut-et-types>) pour leurs représentations de type générées.

> **Remarque :** Bindgen ne déduit pas les règles de conversion propres à un projet et ne résout pas les types inter-modules incomplets.
