# Référence des macros

Référence des marqueurs de déclaration `BIND_*` et `LUDORK_CAST_*` utilisés dans les modules C++ natifs. La syntaxe des options et les détails du processus sont traités sur les pages de tâche dédiées liées ci-dessous.

## Macros de liaison

| Macro | Rôle |
|---|---|
| `BIND_CLASS` | Déclare une classe liée et son nom unique à la racine du module. `callbacks = true` sélectionne les méthodes liées virtuelles non statiques de cette classe pour l’aiguillage de C++ vers Lua. Pour limiter ce composant à une instance par acteur, utilisez [`meta(UniqueComponent = true)`](<Lier une classe.md#composants-dacteur>). |
| `BIND_ENUM` | Expose une énumération C++ à portée comme une table Lua à la racine du module et un type LuaLS |
| `BIND_FUNCTION` | Lie une fonction libre ; `outpins(...)` et `latent(...)` sont des options en ligne |
| `BIND_FUNCTION_GROUP` | Place toutes les fonctions libres liées déclarées dans un en-tête dans une seule table |
| `BIND_METHOD` | Lie une méthode ou une propriété adossée à un getter. Les méthodes entrent dans les métadonnées sauf avec `metadata = false` ; `callback = false` exclut une méthode virtuelle de la sélection automatique des callbacks |
| `BIND_PROPERTY` | Lie une propriété de données d’instance |
| `BIND_INIT` | Lie un constructeur |
| `BIND_REGISTER_EVENT` | Enregistre une entrée d’événement Blueprint |
| `BIND_INJECT` | Injecte du code de liaison piloté par la déclaration à un point pris en charge |
| `BIND_MODULE_PROPERTY` | Expose une propriété de niveau module |
| `BIND_CLASS_PROPERTY` | Expose une propriété de niveau classe ; `readonly = true` bloque les écritures Lua, et `type` définit le type de déclaration Lua généré sans modifier le stockage C++ ni la liaison au runtime |
| `BIND_LUA_REVERSE` | Décrit une adaptation de recherche inverse Lua/C++ |
| `BIND_LUA_HELPER` | Déclare un helper de liaison Lua réutilisable |
| `BIND_MODULE_INIT` | Ajoute un comportement d’initialisation du module |

Laissez les déclarations non exposées sans marqueur. Les décorateurs de classe tels que `invalid_vars(...)` et `rect_range_vars(...)` se placent dans `BIND_CLASS`. Les protocoles de boucle utilisent `loop_node(...)` en ligne, tandis que `BIND_REGISTER_EVENT()` est autonome.

## Syntaxe des annotations et liens par sujet

Les marqueurs variadiques `BIND_*` ne produisent aucun code à la compilation, et Bindgen analyse directement leurs jetons bruts :

- **Jetons bruts et littéraux :** Ne mettez pas entre guillemets les mots-clés tels que `outpins(...)`, `latent(...)`, `nil` ou `function` pour satisfaire l’analyseur C++. Écrivez toujours `nil`, `true` et `false` en minuscules.
- **Listes et données imbriquées :** `defaults` et `parameter_types` utilisent des listes entre accolades. Les valeurs structurées `meta(...)` et les valeurs `default` de propriété utilisent une syntaxe à accolades imbriquables plutôt que du JSON entre guillemets.
- **Valeurs par défaut chaînes et types littéraux :** Mettez entre guillemets les valeurs par défaut chaînes scalaires (y compris `default = "None"`) pour préserver la valeur exacte de la chaîne. Une propriété de classe peut déclarer un type littéral de chaîne Lua restreint avec `BIND_CLASS_PROPERTY(readonly = true, type = "'Add'")` tout en conservant `std::string` en C++.

Les règles détaillées des options de macros spécifiques résident sur leurs pages propriétaires :

- **Chemins de classe, bases et `cast_bases` :** [Déclarer la classe](<Lier une classe.md#déclarer-la-classe>)
- **Modes de conversion de classe (`table_init`, `pure_data`, `dynamic_value`, `opaque_identity`) :** [Contrats de conversion de valeur](<Lier une classe.md#contrats-de-conversion-de-valeur>)
- **Énumérations à portée et `BIND_MODULE_PROPERTY(enum = true)` :** [Lier des énumérations à portée](<Lier une classe.md#lier-des-énumérations-à-portée>) et [Modules d’énumération générés](<Métadonnées générées et stubs.md#modules-dénumération-générés>)
- **Redéfinitions du schéma de métadonnées (`metadata_type`, `metadata_parameters`, `metadata_returns`) :** [Schémas de signature réservés aux métadonnées](<Fonctions, événements et exécution.md#schémas-de-signature-réservés-aux-métadonnées>) et [Lier des énumérations à portée](<Lier une classe.md#lier-des-énumérations-à-portée>)
- **Groupes de fonctions et `nonnull_return = true` :** [Affecter des groupes de fonctions](<Fonctions, événements et exécution.md#affecter-des-groupes-de-fonctions>) et [Déclarer le comportement d’exécution](<Fonctions, événements et exécution.md#déclarer-le-comportement-dexécution>)
- **Options d’injection (`global`, `variadic`) :** [Initialisation, injection et traits de valeur](<Modèles de liaison avancés.md#initialisation-injection-et-traits-de-valeur>)

## Déclarations de cast natif

Dans la section `public` d’une classe, déclarez `LUDORK_CAST_ROOT(Type)` pour une racine de requête ou `LUDORK_CAST_DERIVED(Type, Bases...)` pour un type dérivé, en listant ses bases directes participantes :

- Chaque cible de cast dynamique et chaque classe liée polymorphe doit déclarer sa propre macro ; une déclaration héritée n’enregistre pas un type dérivé.
- Les types de valeur non polymorphes ne nécessitent aucune déclaration de cast.
- Les adaptateurs Lua générés émettent le protocole automatiquement ; leurs classes hôtes publiques doivent le déclarer elles-mêmes.

Les macros génèrent des méthodes virtuelles de requête de sous-objet et `std::string_view ludorkDynamicTypeKey() const noexcept`, sans affecter les noms Lua ni les bases de liaison. Voir [Conversions de pointeurs natifs](<Compilation et organisation des modules.md#conversions-de-pointeurs-natifs>) pour les en-têtes et la sémantique des pointeurs, et [Enveloppes d’objets natifs](<Frontières des valeurs du runtime.md#enveloppes-dobjets-natifs>) pour le comportement d’enveloppe Lua.

> **Remarque :** Le tableau ci-dessus liste les marqueurs pris en charge plutôt que toutes les combinaisons d’options permises. `Pure`, les protocoles d’exécution et les déclarations de propriété sont soumis aux règles de validation de leurs pages dédiées.
