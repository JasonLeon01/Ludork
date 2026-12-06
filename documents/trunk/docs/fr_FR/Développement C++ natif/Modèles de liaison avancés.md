# Modèles de liaison avancés

Utilisez ces modèles d’infrastructure du moteur lorsque les liaisons ordinaires de classes, propriétés, méthodes et fonctions libres ne peuvent pas représenter un contrat requis.

## Décorateurs de métadonnées de classe

Imbriquez les décorateurs de classe dans l’annotation `BIND_CLASS` de la classe propriétaire :

```cpp
BIND_CLASS(callbacks = true,
           invalid_vars(defaultRect, internalState),
           rect_range_vars(defaultRect = texturePath))
class Character : public Actor {
public:
  BIND_METHOD(metadata = false)
  virtual void _applyDirection(float x, float y);
};
```

- `invalid_vars(...)` masque des champs dans les métadonnées de l’éditeur, et `rect_range_vars(...)` relie des champs de rectangle à des champs de ressource ou de plage. Tous deux acceptent des identifiants ordonnés et ne sont valides qu’à l’intérieur de `BIND_CLASS`.
- La sémantique de rectangle au niveau d’une propriété utilise `meta(RectRangeVars = "texturePath")` dans `BIND_PROPERTY`.
- `metadata = false` masque une méthode des métadonnées Blueprint sans désactiver les callbacks virtuels ; utilisez `callback = false` pour vous soustraire à l’aiguillage des callbacks. Voir [Lier une classe](<Lier une classe.md>) et [Déclarer des propriétés](<Lier une classe.md#déclarer-des-propriétés>).

## Événements, travail latent et boucles

```cpp
BIND_REGISTER_EVENT()
BIND_METHOD()
virtual void onCreate();

BIND_METHOD(loop_node(ForEach))
void forEach(const RuntimeValue::Array &values);
```

Les annotations d’événement et de boucle génèrent des métadonnées d’exécution Blueprint ; l’implémentation C++ ou Lua doit exécuter le protocole déclaré. Voir [Déclarer le comportement d’exécution](<Fonctions, événements et exécution.md#déclarer-le-comportement-dexécution>) pour les opérations latentes, les contraintes de retour et les valeurs par défaut.

## Valeurs, maps inverses et helpers

```cpp
BIND_MODULE_PROPERTY()
extern std::string LANGUAGE;

class FocusTransition {
public:
  BIND_CLASS_PROPERTY(readonly = true)
  static const std::string DIRECTIONAL;
};

BIND_LUA_REVERSE(path = "Input.KeyName", source = "sf.Keyboard.Key")
BIND_LUA_HELPER(kind = "cast", path = "Cast")
```

- **Propriétés de module et de classe :** Les propriétés de module sont exposées à la racine du module, et les propriétés de classe sur leur classe propriétaire. Bindgen ne duplique jamais une valeur Lua existante sur un second chemin du runtime.
- **Maps de recherche inverse :** `BIND_LUA_REVERSE` génère une table de recherche inverse des noms à son chemin canonique déclaré.
- **Helpers de liaison :** `BIND_LUA_HELPER` attache des helpers natifs génériques. Le helper `eval` évalue uniquement l’expression de l’appelant, les variables locales optionnelles prenant le pas sur les globales du runtime ; une expression absente ou vide renvoie `nil`, et l’évaluation d’une expression non vide s’exécute de manière synchrone et lève une erreur si elle est appelée depuis une coroutine pouvant céder la main.

## Initialisation, injection et traits de valeur

```cpp
BIND_MODULE_INIT()
void initialiseRuntimeServices(lua_State *state);

BIND_INJECT(global = "_LUDORK_BLUEPRINT_EVENT_VALIDATOR")
void setBlueprintEventValidator(BlueprintEventValidator validator);

BIND_CLASS(opaque_identity = true)
class RuntimeIdentity {};

BIND_CLASS(dynamic_value = true)
class RuntimeValue {};
```

- **Initialisation du module :** `BIND_MODULE_INIT` s’exécute lors de l’ouverture du module natif.
- **Injection de callback :** `BIND_INJECT` nomme un callback source Lua via `global`, le relie à un setter C++ et ne reste valide que tant que cet état Lua est vivant. Avec `variadic = true`, le setter doit accepter `std::function<std::vector<T>(Fixed..., const std::vector<T>&)>` ; l’absence de retour et les valeurs `nil` intérieures ou finales restent distinctes, sans tables d’enveloppe.
- **Traits de valeur et d’identité :** `opaque_identity = true` et `dynamic_value = true` sélectionnent des traits de conversion et d’identité et ne peuvent pas se combiner avec des modes de valeur en table incompatibles. Les sous-systèmes du moteur s’appuient sur des façades de runtime typées et des emplacements de fournisseur fixes plutôt que sur un aiguilleur générique d’opérations par chaîne.

> **Important :** Bindgen doit rester piloté par les déclarations. N’introduisez pas de branches du générateur indexées sur un nom de module, de classe ou de membre de gameplay, et n’utilisez pas un marqueur d’infrastructure pour contourner une conversion non prise en charge.
