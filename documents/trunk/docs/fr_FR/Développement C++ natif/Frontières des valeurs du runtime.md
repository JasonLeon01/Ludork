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

## Contrats natifs compilés

- **Schémas de types compilés :** `<Runtime/TypeSchema.hpp>` définit des descriptions de types natifs récursives. `TypedDataService::compileType` analyse une description de script, et les surcharges typées de `resolveTypedDataValue` et `resolveRuntimeTypedValue` réutilisent ce schéma compilé. Un `NodeDefinition` compilé contient des descriptions de paramètres ordonnées partagées par son `DataNode`, son modèle et ses instances, en compilant le schéma de chaque paramètre lors de sa première validation requise. Les points d’entrée publics qui acceptent des tables de types mutables analysent la description fournie à chaque appel.
- **Enregistrements Blueprint et Actor :** Les descripteurs d’événements Blueprint, les plans d’initialisation des classes générées et les correspondances de champs des composants utilisent des enregistrements natifs, et les services de graphe natifs passent `std::shared_ptr<Graph>`. Les événements Actor fixes conservent leurs arguments typés jusqu’à ce que l’aiguillage des événements ait besoin de valeurs de script, tandis que les broches ouvertes du graphe, les valeurs par défaut, les retours multiples, les contextes locaux partagés et les champs utilisateur conservent une sémantique de valeur dynamique. Les copies natives de composants reconstruisent les valeurs d’enregistrement à partir de leurs types déclarés avant validation ; les écritures de composants fournies par l’appelant sont strictement validées.
- **Contrats numériques :** `RuntimeNumber` est `std::variant<std::int64_t, double>`, également utilisé par `GameplayNumber`. L’accès numérique d’`AttributeSet` convertit à la frontière des champs Lua, tandis que les instantanés et notifications d’`AbilitySystem` conservent `RuntimeNumber` en interne. Les champs Lua détiennent le stockage de la valeur `Current`, y compris les écritures directes et les notifications de surveillance.
- **Possession des caches et `ClassDict` :** Les caches de composants et de descripteurs d’événements utilisent l’indexation à clés faibles de Lua. Des userdata privés possèdent leurs enregistrements natifs tandis que les valeurs Lua associées vivent dans les uservalues des userdata, afin que le GC et le rechargement à chaud les tracent (un pointeur faible C++ n’est pas une référence faible Lua). Les enregistrements de classe appartenant à la session conservent des références explicites et sont effacés à l’arrêt. `ClassDict:getData` renvoie la table de définition partagée d’origine ; modifier cette table ne modifie pas les valeurs par défaut compilées ni les modèles de graphe.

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
