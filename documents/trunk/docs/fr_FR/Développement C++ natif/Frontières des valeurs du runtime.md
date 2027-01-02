# Frontières des valeurs du runtime

Choisissez les types d’API C++ natifs selon les valeurs qu’une interface accepte, la sémantique de possession dont elle a besoin et si elle franchit la frontière de la VM Lua.

## Sélection des types

| Besoin | Type |
|---|---|
| Champs fixes ou ensemble fixe de choix nommés | Une struct, une enum ou un type C++/SFML concret |
| Un choix fini de types de valeurs | `std::variant<T...>` |
| Une valeur pouvant être absente | `std::optional<T>` ; utilisez `std::monostate` lorsque `nil` est une alternative du variant |
| Données récursives compatibles JSON sans VM | `RuntimeData` |
| Possession d’un objet natif connu | Un pointeur typé avec possession partagée ou faible selon le besoin |
| Valeurs de script ouvertes, y compris objets natifs et références | `RuntimeValue` |
| Identité Lua pour l’égalité, les abonnements ou des appels ultérieurs | `RuntimeHandle` ou `RuntimeIdentityPtr`, rattaché à une seule session |

Utilisez `RuntimeValue` pour les frontières ouvertes de script telles que les charges utiles d’événements, les broches Blueprint et les contextes de gameplay partagés. Convertissez vers un type concret avant d’entrer dans un algorithme à contrat fixe, en gardant l’absence distincte de zéro et des conteneurs vides.

La lecture d’une propriété d’instance renvoyant un `RuntimeValue`, une identité opaque ou un `std::shared_ptr<T>` (y compris dans un `std::optional<T>`) ne prolonge pas la durée de vie du propriétaire de la propriété, tandis que les pointeurs empruntés restent dépendants de leur propriétaire. Par exemple, lire `event.instigator` renvoie l’acteur à Lua sans que cet acteur retienne l’événement ; conservez une référence distincte à l’événement si vous avez besoin de ses autres champs par la suite.

## Contrats natifs compilés

- **Schémas de types compilés :** `<Runtime/TypeSchema.hpp>` définit des descriptions de types natifs récursives. `TypedDataService::compileType` analyse une description de script, et les surcharges typées de `resolveTypedDataValue` et `resolveRuntimeTypedValue` réutilisent ce schéma compilé. Les points d’entrée publics qui acceptent des tables de types mutables analysent la description fournie à chaque appel.
- **Enregistrements Blueprint et Actor :** Les descripteurs d’événements Blueprint, les plans d’initialisation des classes générées et les déclarations ordonnées des composants utilisent des enregistrements natifs. Les événements Actor fixes conservent leurs arguments typés jusqu’à ce que l’aiguillage des événements ait besoin de valeurs de script, tandis que les broches Blueprint ouvertes, les valeurs par défaut, les retours multiples, les contextes locaux partagés et les champs utilisateur conservent une sémantique de valeur dynamique. Les copies natives de composants reconstruisent les valeurs d’enregistrement à partir de leurs types déclarés avant validation ; les écritures de composants fournies par l’appelant sont strictement validées.
- **Contrats numériques :** `RuntimeNumber` est `std::variant<std::int64_t, double>`, également utilisé par `GameplayNumber`. L’accès numérique d’`AttributeSet` convertit à la frontière des champs Lua, tandis que les instantanés et notifications d’`AbilitySystem` conservent `RuntimeNumber` en interne. Les champs Lua détiennent le stockage de la valeur `Current`, y compris les écritures directes et les notifications de surveillance.
- **Possession des caches et `ClassDict` :** Les caches de composants et de descripteurs d’événements utilisent l’indexation à clés faibles de Lua. Des userdata privés possèdent leurs enregistrements natifs tandis que les valeurs Lua associées vivent dans les uservalues des userdata, afin que le GC et le rechargement à chaud les tracent (un pointeur faible C++ n’est pas une référence faible Lua). Les enregistrements de classe appartenant à la session conservent des références explicites et sont effacés à l’arrêt. `ClassDict:getData` renvoie la table de définition partagée d’origine ; modifier cette table ne modifie pas les valeurs par défaut chargées ni les méthodes Lua générées.

## Conversion des valeurs Lua

- **Variants et primitives :** Les appels Lua directs passent une alternative de `std::variant` comme sa valeur réelle, sans enveloppe. Les entiers Lua préfèrent les alternatives entières et les nombres à virgule flottante préfèrent les alternatives flottantes ; les nombres fractionnaires ne sont jamais tronqués en entiers. Les chaînes et les booléens exigent leurs types Lua exacts, et les types SFML natifs restent distincts même lorsqu’ils partagent la même forme numérique.
- **Schémas d’énumération :** Un schéma d’énumération tel que `{ enum = "Enums.Engine.Direction" }` résout son module de constantes et valide les valeurs par rapport au type scalaire sous-jacent. Les appels et les valeurs stockées transportent directement le scalaire, et les valeurs hors des choix nommés restent valides lorsque leur type scalaire correspond. Dans un dictionnaire, le `key` d’énumération optionnel doit déclarer explicitement `valueType = "string"` et le dictionnaire reste à clés chaînes au runtime. Les unions stockent leur enveloppe de branche habituelle tout en ne passant que la valeur restaurée au runtime. Voir [Schémas d’énumération](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#schémas-dénumération>).
- **Conversion en données pures :** Utilisée par `RuntimeData` et `BIND_CLASS(pure_data = true)`, la conversion en données pures accepte `nil`, la sentinelle JSON-null enregistrée, les booléens, les nombres finis, les chaînes, les tableaux acycliques et les maps à clés chaînes. Elle rejette les fonctions, les objets natifs, les cycles, les clés invalides et les métatables non reconnues.
- **Tableaux et maps :** Un `{}` Lua vide se convertit en map, tandis que `{ n = 0 }` se convertit en tableau vide. Un `n` entier non négatif préserve la longueur du tableau et les trous `nil`, et les tableaux émis incluent `n`. Les métatables de tableau JSON enregistrées sont acceptées, et les entrées nulles des maps utilisent la sentinelle JSON-null enregistrée pour préserver leurs clés.

## Enveloppes d’objets natifs

Renvoyer un objet natif partagé réutilise d’abord son propriétaire Lua existant. Une fois cette enveloppe collectée, les sources qui exposent le [protocole Cast natif](<Référence des macros.md#déclarations-de-cast-natif>) recherchent une fonction d’écriture enregistrée via `ludorkDynamicTypeKey()`. La fonction d’écriture reçoit la clé de type statique de la source et un `std::shared_ptr` par alias vers son sous-objet ; les bases de conversion générées permettent une récupération de pointeur vérifiée statiquement (y compris les décalages non nuls d’héritage multiple) tout en préservant le bloc de contrôle d’origine.

- **Comportement de repli :** Une fonction d’écriture manquante ou une source non prise en charge retombe sur une enveloppe ordinaire de type statique, y compris pour des bases externes telles que `sf::Drawable` sans protocole Cast ni propriétaire Lua existant. Les types de valeur non polymorphes utilisent leur type statique déclaré, sans enregistrement de fonction d’écriture dynamique.
- **Identité et nettoyage :** L’enveloppe enregistre le type exposé et toutes les adresses de sous-objets des bases de conversion, afin que des renvois répétés préservent l’identité de l’objet Lua. Les adaptateurs de callback Lua libèrent les références capturées via le protocole Cast. Les références Lua opaques préservent leur valeur d’origine et suivent [Références Lua et durée de vie de la session](#références-lua-et-durée-de-vie-de-la-session).

## Conteneurs et vues

- **Conteneurs propriétaires :** `RuntimeData` possède des données indépendantes de la VM dont les copies se détachent lors d’une modification. La méthode C++ non liée `RuntimeData::equals` compare récursivement avec des types de valeurs exacts, des éléments de tableau ordonnés et un contenu de map fondé sur les clés, quel que soit l’ordre d’itération des objets JSON. `RuntimeValue` peut posséder des objets natifs sans VM ou contenir des handles Lua liés à une session ; son `Array` est `std::vector<RuntimeValue>` et sa `Map` est `std::unordered_map<std::string, RuntimeValue>`. La construction depuis `RuntimeData` partage ses conteneurs, tandis que les constructeurs `Array` et `Map` prennent la possession.
- **Vues empruntées :** Lisez les conteneurs via `value.view().array()` ou `.map()`, qui renvoient des vues empruntées optionnelles. L’indexation et l’itération des tableaux produisent `RuntimeValueView`, et `Map::find` distingue une clé absente d’un `nil` stocké. Gardez la source propriétaire vivante et non modifiée tant qu’une vue ou une chaîne empruntée est utilisée. Les vues ne peuvent pas être obtenues à partir de valeurs propriétaires temporaires ; appelez `toValue()`, `toArray()` ou `toMap()` lorsque la possession est nécessaire.
- **Modification et conversion en données pures :** `getMutableIf<Array/Map>()` matérialise ou détache le conteneur en cours de modification. `toData()` partage une branche `RuntimeData` existante ou convertit récursivement les conteneurs passerelle, en rejetant les objets natifs et les handles.

## Champs structurés en C++

Utilisez `ludork::runtime::StructuredArchive` pour convertir une structure C++ en arbre `RuntimeData` et inversement. Définissez `serialize` dans l’espace de noms de la structure. La lecture reçoit une structure modifiable et l’écriture une structure constante. Les deux utilisent la même déclaration de champs.

```cpp
#include <Runtime/StructuredArchive.hpp>

struct Label {
    std::string text;
    float opacity = 1.f;
};

template <typename T>
    requires std::same_as<std::remove_const_t<T>, Label>
void serialize(auto& archive, T& label) {
    archive.field("text", label.text);
    archive.defaulted("opacity", label.opacity, 1.f);
}

Label roundTrip(const Label& label) {
    using ludork::runtime::StructuredArchive;
    RuntimeData data = StructuredArchive::write(label, "Label");
    return StructuredArchive::read<Label>(data, "Label");
}
```

| Méthode | En lecture | En écriture |
|---|---|---|
| `field(name, value)` | Exige la présence de la clé | Écrit le champ |
| `optional(name, value)` | Laisse le membre inchangé si la clé manque | Écrit le membre même s’il a sa valeur initiale (écrit `null` pour un `std::optional<T>` vide) |
| `defaulted(name, value, fallback)` | Affecte `fallback` si la clé manque | Omet le champ s’il est égal à `fallback` |
| `present(name, opt)` | Réinitialise `std::optional<T>` si la clé manque ou vaut `null` | Omet la clé si vide ; écrit toute valeur présente, y compris `false` et zéro |
| `omitEmpty(name, container)` | Vide le conteneur si la clé manque | Omet la clé si le conteneur est vide |

Une valeur `null` explicite reste soumise au contrôle de type sauf si le membre est un `std::optional<T>` : par exemple, un champ `opacity` absent donne `1.f`, zéro reste zéro et `null` déclenche une erreur ; de même, `AutoTile.materialParameters` accepte un objet et refuse `null`.

- **Accès direct à un dictionnaire :** Construisez `StructuredArchive::Reader` à partir d’une vue empruntée `RuntimeMapView` ou `StructuredArchive::Writer` à partir d’un `RuntimeData::Map` modifiable, suivi d’un nom de source pour le diagnostic (absent des données écrites et affiché dans les chemins d’erreur tels que `Window.labels[0].text`). Seuls les champs demandés sont lus. Utilisez `reader.record("fonts").required<RuntimeArrayView>("value")` pour emprunter un tableau imbriqué obligatoire sans copie, `valueOr<T>(name, fallback)` pour n’utiliser la valeur de repli qu’en l’absence de clé, `find(name)` pour obtenir une vue empruntée facultative distinguant clé absente et `null` explicite, et `findAs<T>(name)` pour obtenir un pointeur emprunté sur un type stocké exact (`nullptr` si la clé manque ou si le type diffère, utile lorsque les deux cas indiquent un défaut de cache). Gardez la source vivante et inchangée tant que ces vues et pointeurs sont utilisés.
- **Tuples :** `StructuredArchive::tuple(source, a, b, c)` construit un tableau `RuntimeData` dans l’ordre des arguments (cet ordre compte lorsque le tableau entre dans le calcul d’une clé de cache).
- **Types pris en charge :** Utilisez `std::vector<T>` pour les tableaux, `std::array<T, N>` pour les longueurs fixes et `std::unordered_map<std::string, T>` pour les objets. `RuntimeNumber` préserve la distinction entre entiers et nombres à virgule flottante. Le codec des entiers accepte `std::int8_t` et `std::uint8_t`, tandis que les types de caractères (`char`, `wchar_t`, `char8_t`, `char16_t`, `char32_t`) nécessitent un codec explicite.
- **Énumérations à portée limitée et types SFML :** Pour stocker une énumération à portée limitée `E` sous forme d’entier sous-jacent, définissez `void validateArchiveEnum(E value, const std::string& source)` dans son espace de noms ou comme fonction amie de la classe englobante. Appelée en lecture comme en écriture, elle doit lever `std::invalid_argument` pour toute valeur hors de l’ensemble autorisé (y compris les écarts entre membres) ; sinon, fournissez une spécialisation de `StructuredCodec<E>` pour que le code compile. Incluez `<Runtime/Graphics/StructuredTypes.hpp>` pour les vecteurs, rectangles et couleurs SFML (quatre canaux RGBA entiers dans `0..255` ; passez `StructuredCodec<sf::Color>::Channels::RgbOrRgba` en troisième argument de `read<sf::Color>` pour accepter le format RGB avec un alpha implicite de 255).

## Références Lua et durée de vie de la session

Le passage ordinaire d’arguments et de résultats préserve `RuntimeValue` directement. Pour les opérations explicites de conversion et de référence Lua, incluez `<Runtime/RuntimeReference.hpp>` :

| Opération | Comportement |
|---|---|
| `intern` | Obtient le handle requis par `get`, `set` et `invoke` ; réutilise un handle existant ou crée une nouvelle table Lua à partir d’un conteneur propriétaire |
| `retain` | Conserve les scalaires et les handles non scalaires existants ; convertit les conteneurs propriétaires en nouvelles tables Lua |
| `snapshot` | Copie les tableaux acycliques ordinaires ou les maps à clés chaînes tout en préservant les références imbriquées de fonctions et d’objets ; les autres tables et les liaisons à identité opaque conservent leur identité |
| `data` | Convertit en données pures, en rejetant les objets natifs et les références non convertissables |

`snapshot` préserve la longueur du tableau via `n`, omet les champs de map `nil` et est indépendant du clonage des valeurs par défaut de classe et d’instance.

Les appels Lua préservent toutes les valeurs de retour (y compris les `nil` intermédiaires et finaux) et propagent les erreurs. Les handles ne peuvent pas franchir les VM Lua et deviennent invalides à la fermeture de leur session. Un handle vide ou un pointeur d’identité vide s’enveloppe en `nil` dans `RuntimeValue`.
