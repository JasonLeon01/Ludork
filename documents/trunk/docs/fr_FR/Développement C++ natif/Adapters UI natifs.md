# Adapters UI natifs

Ajoutez un contrôle C++ natif au contrat d’UI déclarative de Ludork afin que le runtime, PreviewHost et le registre de contrôles de l’éditeur partagent une seule définition de descripteur. Ce processus s’applique aux projets C++ Source et suppose que vous connaissez le [Contrat du runtime de l’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Contrat du runtime.md>).

## Contrat des descripteurs

Les descripteurs de contrôles système résident dans `Engine/Source/Core/include/UI/UiControlAdapterDescriptors.hpp` et utilisent la X-macro privée `BIND_UI_CONTROL` (et non une annotation Core bindgen) :

```cpp
BIND_UI_CONTROL(TAG, CONTROL_ID, ADAPTER, DISPLAY_NAME, CATEGORY,
                CHILD_POLICY, SLOT_TYPE, ...PROPERTIES)
```

| Argument | Signification |
|---|---|
| `TAG` | Étiquette C++ unique utilisée pour spécialiser `UiControlAdapterTraits` |
| `CONTROL_ID` | Identifiant sérialisé stable du contrôle système ; doit être le chemin canonique à la racine du module de la classe native |
| `ADAPTER` | Identifiant de l’adapter au runtime ; doit correspondre à `CONTROL_ID` |
| `DISPLAY_NAME` | Libellé affiché dans la Palette |
| `CATEGORY` | Catégorie de la Palette |
| `CHILD_POLICY` | `UiChildPolicy::None`, `Single` ou `Multiple` |
| `SLOT_TYPE` | `UiControlSlotType::None`, `Canvas` ou `List` |
| `...PROPERTIES` | Un ou plusieurs descripteurs de propriétés |

Pour chaque contrôle système, `CONTROL_ID` et `ADAPTER` doivent être des chemins canoniques identiques (par exemple `Engine.Canvas` pour un `Canvas` lié dans `Engine`) ; les identifiants imbriqués ou abrégés sont invalides. Avant d’exporter les descripteurs, le registre natif valide les ID, les types et valeurs par défaut des propriétés, les responsabilités des propriétés et l’enregistrement des adapters.

### Macros de descripteur de propriété

Chaque descripteur de propriété prend `(ID, DISPLAY_NAME, TYPE, REQUIRED, DEFAULT_JSON)` et utilise l’une des trois macros :

| Macro | Portée |
|---|---|
| `UI_CONTROL_COMMON_PROPERTY` | Propriété partagée appliquée à tous les contrôles |
| `UI_CONTROL_PROPERTY` | Propriété sérialisée lue et appliquée par l’adapter du runtime |
| `UI_CONTROL_EDITOR_PROPERTY` | Propriété réservée à l’éditeur et à l’aperçu |

Les contrôles de texte brut incluent `UI_CONTROL_PLAIN_TEXT_PROPERTIES(DEFAULT_SIZE)`, et les contrôles de texte enrichi incluent `UI_CONTROL_RICH_TEXT_PROPERTIES`. Ces groupes de propriétés déterminent aussi le type `TextConfig` attendu pour la validation de l’éditeur et de l’empaquetage.

`PreviewHost --describe` exporte un registre de contrôles dont `formatVersion` vaut `1`, où chaque propriété comporte un objet `limits` (vide lorsqu’aucune borne numérique supplémentaire ne s’applique). Une paire `value` fixe le minimum et le maximum inclus pour la valeur ou chaque composante du vecteur (par exemple `"limits": {"value": [1, 512]}` pour `characterSize`), tandis que `Engine.SurfaceProperties` associe une paire de bornes à chacune des clés `hue`, `opacity`, `lightBlock` et `lightingWeight`. Les valeurs par défaut doivent respecter à la fois le type et les bornes déclarés.

### Décodage et contrôles particuliers

Le JSON de la ressource est lu comme `RuntimeData` et chaque propriété est décodée via son descripteur en `UiControlPropertyValue`. Les fabriques reçoivent le dictionnaire `UiControlProperties` décodé, et les setters reçoivent une valeur de propriété typée.

- **Propriétés d’énumération (`Image::DrawAs`) :** Le `drawAs` d’Image utilise l’énumération C++ liée `Image::DrawAs`, exportée sous `Engine.ImageDrawAs`. Le JSON stocke le nom du membre, tandis que le décodage natif et les setters du runtime transportent la valeur d’énumération elle-même (`AssetInstance:setProperty` passe donc `Engine.ImageDrawAs.Tile`). Gardez synchronisés le décodeur, le variant de valeur de propriété, le sélecteur d’énumération du panneau Détails, la validation de la Toolchain et les déclarations générées.
- **Enfants servant de modèle (`Engine.WrapBox`) :** Utilise `UiChildPolicy::Single` et des Slots de liste, en traitant son enfant déclaré comme un modèle pour des instances répétées. Voir [Schéma des ressources UI et registre des contrôles](<../Scripts Lua et Blueprint/UI déclarative/Schéma des ressources et registre des contrôles.md>).

## Enregistrer un contrôle natif

1. Implémentez le type de contrôle natif avec les opérations génériques d’adapter pour la construction, l’affectation des propriétés, la mesure, la disposition et l’attachement des enfants.
2. Ajoutez une entrée `BIND_UI_CONTROL` à `LUDORK_UI_CONTROL_DEFINITIONS` avec un ID de contrôle canonique stable, une politique d’enfants et un type de Slot.
3. Déclarez les propriétés en utilisant les types de propriétés et la gestion des ressources déjà pris en charge. L’introduction d’un nouveau type de propriété exige aussi de mettre à jour le décodeur natif, l’éditeur et la Toolchain.
4. Enregistrez l’étiquette dans `UiControlAdapterRegistry`, en fournissant la fabrique, le setter, la fonction de disposition et les callbacks d’enfants requis par le descripteur. Le registre copie les ID de propriétés d’adapter directement depuis le descripteur.
5. Compilez le projet C++ avec `ludork-toolchain build native-build <project> Debug` pour actualiser PreviewHost, mettre à jour le registre de contrôles et valider les ressources UI. Les contrôles qui utilisent des types de propriétés existants ne nécessitent pas de recompiler l’éditeur ni la Toolchain.

### Adapters de référence intégrés

- **`Engine.TabView` (contrôle Input sans enfant) :** Sérialise uniquement la construction et les ressources visuelles, en liant les libellés et les callbacks au runtime. Voir [Schéma des ressources UI et registre des contrôles](<../Scripts Lua et Blueprint/UI déclarative/Schéma des ressources et registre des contrôles.md>) et [Contrôles UI interactifs et déclaratifs](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md>).
- **`Engine.CharacterView` (contrôle Visual animé sans enfant) :** Construit l’état d’aperçu natif à partir de `size`, de la texture et du `Rect`, de l’échelle de l’acteur, de l’animation, de `surfaceProperties`, de la référence de matériau et des paramètres d’instance (le descripteur déclare `surfaceProperties` avec le type `Engine.SurfaceProperties` et la valeur JSON par défaut `{}`). La classe du contrôle possède le recadrage, l’avancement des images et la composition des effets, tandis que l’adapter gère la conversion des chemins de ressources et l’affectation des propriétés.

Pour les artefacts de compilation de l’aperçu, la publication du registre et les règles d’empaquetage, voir [PreviewHost : compilation, publication et dépannage](<../PreviewHost/Compilation, publication et dépannage.md>).

> **Remarque :** Les contrôles natifs doivent résider dans le code source UI Core du projet et satisfaire la frontière de dépendances du runtime d’aperçu ; les extensions de l’éditeur ne peuvent pas enregistrer de contrôles natifs dans la Palette. Les contrôles avec `UiChildPolicy::None` ne peuvent pas héberger d’enfants, et `UiChildPolicy::Single` accepte au plus un enfant.
