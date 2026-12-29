# Métadonnées générées et stubs

Le pipeline de liaison native lit une seule fois les macros de déclaration C++ pour générer le code de liaison Lua, les déclarations LuaLS, les métadonnées Blueprint, les traits de conversion privés et les modules d’énumération.

> **Important :** Les fichiers générés sont des artefacts de compilation. Modifiez les déclarations C++ et recompilez plutôt que de modifier les fichiers générés à la main.

## Sorties du pipeline

Chaque module produit cinq catégories de sorties qui s’accordent sur les chemins canoniques des modules, les noms de classes, les groupes de fonctions et l’ordre des paramètres (les métadonnées ajoutant les détails d’exécution Blueprint et d’éditeur) :

1. Des unités d’enregistrement stables `<Module>.<NativeClass>.auto.cpp` et un `<Module>.stub.auto.cpp` pour le module Lua natif.
2. `Scripts/stub/<Module>.d.lua` pour l’outillage du langage Lua (couvrant l’ensemble de l’API de script, y compris les membres `metadata = false`).
3. `Scripts/<Module>_meta.lua` pour le catalogue Blueprint de l’éditeur.
4. `<Module>.traits.auto.hpp` pour les traits de conversion privés du module.
5. Des modules purs `Scripts/Enums/<Module>/<Name>.lua` avec annotations en ligne pour les énumérations liées et les maps de constantes marquées.

Les noms de fichiers des unités de classe dérivent du nom de type C++ qualifié, indépendamment de l’option Lua `name`. `<Module>.stub.auto.cpp` enregistre le module, appelle les unités de classe dans l’ordre de liaison et fournit le générateur de stubs LuaLS. Les noms générés et l’inclusion dans les métadonnées suivent [Lier une classe](<Lier une classe.md>) et [Fonctions, événements et exécution](<Fonctions, événements et exécution.md>).

Core bindgen et LuaSF préservent les commentaires `///` multilignes dans les fichiers `.d.lua` et convertissent les commandes Doxygen reconnues (telles que `\param` et `\return`) en balises `@`.

Les compilations desktop finalisent les stubs natifs en appelant le symbole exporté `<Module>_write_stub` via `Engine/Tools/NativeStubDump`, sans créer de VM Lua. Le générateur n’ajoute `copy` et `deepcopy` que lorsque les `StructTraits` compilés confirment une sémantique de valeur indépendante.

Les dépendances runtime des modules sont copiées avant le chargement, et la compilation native agrégée actualise les stubs même lorsqu’un module n’a pas fait l’objet d’une nouvelle édition de liens (les compilations croisées conservent leurs stubs sources). Les traits de conversion générés ne sont fournis qu’aux unités de liaison générées, via leur PCH de liaison ou par inclusion forcée lorsque le PCH est désactivé (voir [Compiler le projet](<Compilation et organisation des modules.md#compiler-le-projet>)).

## Valeurs par défaut et types

| Type de valeur C++ | Métadonnées Blueprint | LuaLS |
|---|---|---|
| Type lié nommé | Référence complète module/type | Nom de type qualifié |
| Énumération native ou LuaSF liée | `{ enum = "Enums.<Module>.<Name>" }` | Type d’énumération qualifié existant |
| `std::vector<T>` ou `std::array<T, N>` | `{ list = T }` | Tableau de `T` |
| Map à clés chaînes | `{ dict = T }` | Dictionnaire à clés chaînes de `T` |
| `std::pair<T1, T2>` ou `std::tuple<T...>` | `{ tuple = { T1, T2, ... } }` | Champs numériques fixes (par exemple `{ [1]: integer, [2]: string }`) |
| `std::variant<T...>` | `{ union = { T1, T2, ... } }` | Union des alternatives |
| `std::monostate` | `"nil"` | `nil` |
| `std::optional<T>` | `T` | `T` ou `nil` |
| Type `pure_data` | `any` | Alias récursif `<Module>.<Name>Value` |
| `std::function` ou `StrictFunction` | `function` | Signature de callback déclarée |

Les correspondances s’appliquent récursivement. Le type de métadonnées explicite `Pair` sélectionne un contrôle d’éditeur numérique à deux composantes, distinct d’une paire ou d’un tuple C++ hétérogène. Voir [Conversion des valeurs Lua](<Frontières des valeurs du runtime.md#conversion-des-valeurs-lua>) pour les règles de conversion du runtime et [Déclarer des callbacks stricts](<Fonctions, événements et exécution.md#déclarer-des-callbacks-stricts>) pour la validation des résultats de callback.

- **Valeurs par défaut :** Bindgen dérive les valeurs par défaut des initialiseurs de membres booléens, numériques, chaînes et de table vide lorsque cela est pris en charge ; les valeurs par défaut complexes utilisent la syntaxe à accolades de [Déclarer des propriétés](<Lier une classe.md#déclarer-des-propriétés>). Un initialiseur `{}` de variant sélectionne sa première alternative ; spécifiez la branche explicitement en cas d’ambiguïté. Les valeurs par défaut explicites d’union non prises en charge font échouer la génération.
- **Receveur `self` des métadonnées :** Les méthodes non statiques ordinaires reçoivent un premier paramètre `self` réservé aux métadonnées, typé comme le module ou la classe propriétaire, avec `default[1] = "self"`. Les fonctions statiques et les entrées d’événement enregistrées l’omettent. Les déclarations C++, l’enregistrement Lua natif et les signatures d’appel par deux-points de LuaLS conservent leurs arguments métier d’origine.
- **Alignement des paramètres et de `nil` :** Les annotations `defaults` et `parameter_types` décrivent les paramètres métier C++ ; Bindgen décale leurs indices de métadonnées après `self` tout en préservant les valeurs. Les valeurs par défaut `nil` explicites émettent des entrées nommées `defaultUnset` afin que les champs de saisie de l’éditeur restent non définis. Voir [Schéma des métadonnées et décorateurs](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md>) pour le schéma, les littéraux d’union étiquetés et le comportement de l’éditeur.
- **Groupes de fonctions des singletons :** Un singleton `BIND_CLASS` génère aussi des métadonnées pour son groupe de fonctions lié. Ces enveloppes ciblent déjà le singleton, leurs paramètres de métadonnées omettent donc `self`, tandis que les méthodes de classe conservent leur receveur typé (`Engine.Input` et `Engine.Service` suivent cette répartition).
- **Codecs de callback LuaSF :** LuaSF fournit `LUASF_CALLBACK_CODECS_FILE` pour les alias de callback à conventions d’appel particulières. Bindgen associe les codecs par alias sémantique avant l’expansion du type canonique et les préserve à travers les conteneurs imbriqués. Les manifestes manquants ou incompatibles et les types canoniques non concordants font échouer la génération ou la compilation.

## Modules d’énumération générés

Une compilation native desktop appelle `<Module>_write_enum_catalogue` via `NativeStubDump` (sans créer de VM Lua) pour lire les entiers réels des énumérateurs C++ et les valeurs scalaires des maps `const` marquées `BIND_MODULE_PROPERTY(enum = true)`, en écrivant un catalogue sous `Intermediate`. `ludork-toolchain codegen enum-modules` émet ensuite une table locale de constantes annotée et une instruction de retour par énumération sous `Enums.Engine`, `Enums.GlobalCore` ou l’espace de noms du module propriétaire, en correspondance avec les exports des tables natives.

- **Énumérations LuaSF :** Les modules sous `Enums.sf` sont générés à partir de `sfml_api.json`. Les noms imbriqués correspondent à des sous-répertoires (comme `Enums/sf/Keyboard/Scan.lua`), et l’alias `Scancode` se résout en `Enums.sf.Keyboard.Scan`. Leur génération n’ajoute pas de nœuds Blueprint.
- **Format des annotations :** Les modules d’énumération portent leurs propres annotations, sans fichiers stubs miroirs. Les énumérations natives définissent une table `---@class` pour `Enums.<Module>.<Name>`, et chaque constante scalaire porte son type d’API natif (par exemple `A = (0 --[[@as sf.Keyboard.Key]])`), tandis que les définitions d’énumérations natives résident dans `Engine.d.lua`, `LuaSF.d.lua` et les autres stubs propriétaires. Les maps de constantes primitives partagent l’identité de table `---@class` avec des types de membres scalaires déduits. Chaque module stocke chaque constante une seule fois et renvoie la table locale, sans `---@meta` ni construction de classe au runtime.
- **Possession et empaquetage :** Le générateur n’écrit que le contenu modifié, ne supprime les sorties périmées et les stubs d’énumération obsolètes que lorsqu’ils portent son marqueur de génération, et refuse les collisions avec des fichiers écrits à la main. Les modèles de l’éditeur et les caches natifs livrent les modules sources d’énumération sans arborescence de stubs d’énumération (en conservant les autres stubs d’API native) ; les paquets de jeu incluent les modules sources d’énumération et excluent l’arborescence de stubs.
- **Exigence des compilations croisées :** Les compilations croisées et les compilations avec modules Lua statiques exigent des modules sources d’énumération générés par une compilation native desktop antérieure. Les fichiers manquants font échouer la vérification préalable en indiquant leurs chemins, plutôt que de deviner les valeurs des constantes ; recompilez sur desktop après avoir modifié des énumérations natives ou des maps marquées.
- **Énumérations appartenant au projet :** Les documents de données générales, d’animation et de particules génèrent des énumérations du projet. Les métadonnées natives peuvent les référencer via `metadata_type = { enum = "Enums.Particle", valueType = "string" }` sans changer le paramètre chaîne C++ ni la valeur d’API Lua. Voir [Données générales et configuration des textes](<../Guide de l’éditeur/Données générales et configuration des textes.md>).

## Régénération

Lancez la compilation CMake normale pour ajouter, mettre à jour ou supprimer les unités de classe générées et les sorties de module. Bindgen analyse les en-têtes publics dans un ordre de chemins sensible à la casse, avec des séparateurs `/` sur toutes les plateformes, et écrit en UTF-8 sans BOM avec des fins de ligne LF.

- **Écritures atomiques et marqueurs :** Bindgen compare les octets avant d’écrire, préservant les dates de modification des fichiers inchangés (la régénération d’un fichier CRLF le normalise en LF). Les fichiers modifiés sont écrits à côté de leur destination puis remplacés atomiquement, ce qui préserve les permissions des fichiers et laisse le fichier précédent intact en cas d’échec. Les sorties marquées par le générateur n’écrasent jamais des fichiers écrits à la main, et les unités de liaison obsolètes ne sont supprimées qu’après vérification de leur marqueur.
- **Estampille d’achèvement :** L’estampille d’achèvement des liaisons est mise à jour après chaque génération réussie, même lorsque tous les octets de sortie sont inchangés, signalant à CMake que les entrées sont traitées sans modifier inutilement les horodatages générés. Les modifications des en-têtes inclus peuvent tout de même recompiler les unités de classe dépendantes.
- **Sorties périmées :** Si une sortie générée semble périmée, vérifiez que l’en-tête annoté appartient à l’ensemble d’en-têtes publics configuré du module, examinez les diagnostics du générateur et recompilez.

## Views UI générées

Les Views UI et les déclarations de fenêtres utilisent un générateur distinct, `ludork-toolchain assets ui-assets generate <project-root>`. Voir [Processus de création de l’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) pour la possession des fichiers générés et les étapes d’export.
