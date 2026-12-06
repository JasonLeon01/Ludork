# GlobalFunctions Lua API

`GlobalFunctions` expose des fonctions libres natives organisées dans les tables de groupe `Components`, `Manager`, `NodeGraph` et `UI`. Toutes les fonctions de cette page sont des utilitaires statiques réservés à Lua, sans receveur `self`, et ne créent pas de nœuds Blueprint (`Scripts/GlobalFunctions_meta.lua` est vide).

Les déclarations se trouvent dans `Scripts/stub/GlobalFunctions.d.lua` et `Engine/Source/GlobalFunctions/include/GlobalFunctions`. Chaque fonction groupée n’existe que sur sa table de groupe. Les modules de fonctions Blueprint Lua sous `Scripts/GlobalFunctions` (comme `require("GlobalFunctions.Math")`) se chargent séparément et ne sont pas membres de cette table racine native.

## Chargement

Voir [Runtime Lua et modules](<../../Runtime Lua et modules.md#entrée-et-ordre-des-modules>) pour l’ordre de chargement des modules.

## Components

Le groupe `Components` prend en charge les métadonnées de classe, la sérialisation et l’attachement de composants. Les fonctions préfixées par `_` et les fonctions marquées `metadata = false` sont de l’infrastructure du runtime ; le gameplay du projet doit plutôt utiliser le workflow public des classes et des composants.

> **Remarque :** `getComponentFieldValue` et `setComponentFieldValue` exigent que l’instance de composant déclarée soit présente. Un composant absent ou d’un type incorrect lève une erreur au lieu d’être reconstruit.

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `_cloneComponentValue` | `value: any`, `valueType: any = nil`, `declaringModule: any = nil` | `any` | Infrastructure du runtime. |
| `_cloneComponentFieldValue` | `componentType: any`, `fieldName: string`, `value: any` | `any` | Infrastructure du runtime. |
| `isComponentType` | `value: any` | `bool` | — |
| `getComponentTypes` | `classValue: any` | `table` | — |
| `getComponentFieldDefaults` | `componentType: any` | `table` | — |
| `getComponentFieldMap` | `classValue: any` | `table` | — |
| `componentFromData` | `componentType: any`, `data: any` | `any` | — |
| `componentToData` | `value: any` | `table` | — |
| `_getComponentFieldTarget` | `object: any`, `fieldName: string` | `any`, `string?`, `any` | Infrastructure du runtime. |
| `getComponentFieldValue` | `object: any`, `fieldName: string`, `defaultValue: any = nil` | `any` | — |
| `setComponentFieldValue` | `object: any`, `fieldName: string`, `value: any` | `bool` | — |
| `_isBlankValue` | `value: any` | `bool` | Infrastructure du runtime. |
| `_mergeComponentDefaults` | `object: any` | — | Infrastructure du runtime. |
| `normaliseInstanceComponents` | `object: any` | — | — |
| `attachInstanceComponents` | `object: any` | `any[]` | — |

## Manager

Wrappers pratiques autour des gestionnaires natifs de ressources audio, de polices, de textures et de shaders.

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSoundBuffer` | `filePath: string` | `sf.SoundBuffer` | Exige un chemin logique complet `/Game/Assets/...`. |
| `playSE` | `filename: string`, `filter: Engine.SoundFilter = nil` | `sf.Sound` | Chemin relatif à la catégorie. |
| `playVoice` | `filename: string`, `filter: Engine.SoundFilter = nil`, `refActor: sf.Transformable = nil`, `minDistance: float = 64` | `sf.Sound` | Chemin relatif à la catégorie. |
| `playMusic` | `musicType: string`, `filename: string`, `filter: Engine.MusicFilter = nil` | `sf.Music` | Chemin relatif à la catégorie. |
| `stopSound` | — | — | — |
| `stopVoice` | — | — | — |
| `stopMusic` | `musicType: string` | — | — |
| `loadFont` | `filename: string` | `sf.Font` | Chemin relatif à la catégorie. |
| `getFont` | `fontName: string` | `sf.Font` | — |
| `getFontFilename` | `fontName: string` | `string` | — |
| `getFontList` | — | `string[]` | — |
| `getFontFilenameList` | — | `string[]` | — |
| `hasFont` | `fontName: string` | `bool` | — |
| `loadTexture` | `subFolder: string`, `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadBlock` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadCharacter` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadSystem` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadTileset` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadAutotile` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadFog` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadTransition` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Chemin relatif à la catégorie. |
| `loadShader` | `shaderPath: string`, `shaderType: sf.Shader.Type = nil` | `sf.Shader` | Chemin relatif à la catégorie. |
| `loadFullShaderWithGeo` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Chemins relatifs à la catégorie. |
| `loadGeoShader` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Chemins relatifs à la catégorie. |

## NodeGraph

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `initLatent` | — | — | Initialise la prise en charge des nœuds latents ; infrastructure du runtime (`metadata = false`). |

## UI

`HexColor` est surchargée pour une chaîne hexadécimale ou un entier compacté. Les deux surcharges utilisent `alpha = 255` par défaut lorsque l’entrée ne spécifie pas de canal alpha.

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `HexColor` | `value: string`, `alpha: int = 255` | `sf.Color` | Surcharge de fonction pour chaîne. |
| `HexColor` | `value: int`, `alpha: int = 255` | `sf.Color` | Surcharge de fonction pour entier compacté. |
| `GetRosyBrown` | — | `sf.Color` | — |
| `GetCopper` | — | `sf.Color` | — |
| `GetSage` | — | `sf.Color` | — |
| `GetTeal` | — | `sf.Color` | — |
| `GetMutedPurple` | — | `sf.Color` | — |
| `GetTaupe` | — | `sf.Color` | — |
| `GetTerraCotta` | — | `sf.Color` | — |
| `GetOchre` | — | `sf.Color` | — |
| `GetFernGreen` | — | `sf.Color` | — |
| `GetSteelBlue` | — | `sf.Color` | — |
| `GetDimGrey` | — | `sf.Color` | — |
| `GetCharcoal` | — | `sf.Color` | — |

## Limites

Les utilitaires par catégorie n’acceptent que des chemins relatifs à la catégorie et ajoutent leur préfixe `/Game/Assets/...` (par exemple `loadCharacter("actors/Hero.png")` et `playSE("cursor.ogg")`). Les données stockées et `getSoundBuffer(filePath)` exigent à la place des chemins logiques complets. Les échecs de chargement suivent le contrat du gestionnaire natif.