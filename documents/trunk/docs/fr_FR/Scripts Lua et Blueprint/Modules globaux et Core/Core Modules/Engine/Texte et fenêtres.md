# Engine : Texte et fenêtres

Cette page documente les fonctions de construction de configuration de texte et les utilitaires de mesure (`Engine.TextConfig`, `Engine.TextLayout`), les enregistrements de style de texte (`TextOutlineConfig`, `TextGlowConfig`, `TextGradientConfig`, `TextStyle`, `PlainTextConfig`, `RichTextConfig`), les contrôles de texte (`PlainText`, `RichText`) et les fenêtres découpées en 9 parties (`Window`). Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible dans les Blueprints ; les fonctions libres ne prennent pas de receveur.

## Engine.TextConfig

Construit des configurations de texte simple et enrichi validées pour `Global.Data` et l’UI déclarative. Les tables d’entrée doivent être compatibles JSON ; les fonctions, les objets natifs et les cycles sont rejetés. Pour la création dans l’éditeur, voir [Configuration de texte](<../../../../Guide de l’éditeur/Données générales et configuration des textes.md#configuration-de-texte>).

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `buildPlain` | `data: table`, `sourceName: string` | `Engine.PlainTextConfig` | — |
| `buildRich` | `data: table`, `sourceName: string` | `Engine.RichTextConfig` | — |

## Engine.TextLayout

Mesure, tronque et répartit le texte UTF-8 sur plusieurs lignes sans modifier le contrôle de texte fourni ; `maxWidth` doit être positif et fini.

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `measurePlainText` | `control: Engine.PlainText`, `text: string` | `number` | — |
| `measureRichText` | `source: Engine.RichText`, `text: string` | `number` | — |
| `fitPlainText` | `text: string`, `maxWidth: number`, `control: Engine.PlainText` | `string` | Renvoie `text` inchangé s’il tient ; sinon tronque aux frontières de graphèmes et ajoute `.` dans la limite de `maxWidth` (ou renvoie `""` si même `.` ne tient pas). |
| `wrapPlainText` | `text: string`, `maxWidth: number`, `control: Engine.PlainText` | `string` | — |
| `wrapRichText` | `text: string`, `maxWidth: number`, `source: Engine.RichText` | `string` | — |

La mesure et la mise en lignes du texte enrichi appliquent la configuration définie sur le contrôle fourni (y compris les styles de balises nommées) sans modifier son texte ni son état de lecture.

## TextOutlineConfig

Configure la couleur et l’épaisseur du trait de contour pour le texte simple.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `color` | `sf.Color` | — | — |
| `thickness` | `float` | `0` | — |

## TextGlowConfig

Configure le rendu d’une lueur douce autour du texte simple ou enrichi.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `enabled` | `bool` | `false` | — |
| `color` | `sf.Color` | — | — |
| `radius` | `float` | `0` | — |
| `intensity` | `float` | `0` | — |

## TextGradientConfig

Configure un dégradé appliqué aux glyphes du texte à partir d’une courbe de couleur. Utilisez les constantes en lecture seule `Engine.TextGradientConfig.HORIZONTAL` (`"horizontal"`) et `VERTICAL` (`"vertical"`) pour `direction` (`VERTICAL` par défaut).

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `enabled` | `bool` | `false` | — |
| `direction` | `string` | `"vertical"` | `"horizontal"` ou `"vertical"`. |
| `curve` | `Engine.Vector4Curve` | — | — |

## TextStyle

Définit les attributs de typographie, d’espacement, de remplissage et de contour des caractères pour une portion de style de texte enrichi.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `characterSize` | `int` | — | — |
| `bold` | `bool` | — | — |
| `italic` | `bool` | — | — |
| `underlined` | `bool` | — | — |
| `strikeThrough` | `bool` | — | — |
| `fillColor` | `sf.Color` | — | — |
| `letterSpacing` | `float` | — | — |
| `lineSpacing` | `float` | — | — |
| `outlineColor` | `sf.Color` | — | — |
| `outlineThickness` | `float` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `enableStyle` | `text: sf.Text` | — | — |
| `adaptStyle` | `inStyle: Engine.TextStyle` | — | — |

## PlainTextConfig

Enregistrement de configuration validé pour les contrôles `Engine.PlainText` et les instances `Engine.TextParticle`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"plainTextConfig"` | — |
| `name` | `string` | — | — |
| `font` | `sf.Font` | — | — |
| `characterSize` | `int` | `30` | — |
| `style` | `uint32_t` | — | — |
| `slantAngle` | `float` | `0` | — |
| `fillColor` | `sf.Color` | — | — |
| `letterSpacing` | `float` | `1` | — |
| `lineSpacing` | `float` | `1` | — |
| `lineAlignment` | `sf.Text.LineAlignment` | — | — |
| `outline` | `Engine.TextOutlineConfig` | — | — |
| `glow` | `Engine.TextGlowConfig` | — | — |
| `gradient` | `Engine.TextGradientConfig` | — | — |

## RichTextConfig

Enregistrement de configuration validé pour les contrôles `Engine.RichText`, y compris les styles de balises nommées.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"richTextConfig"` | — |
| `name` | `string` | — | — |
| `font` | `sf.Font` | — | — |
| `lineAlignment` | `sf.Text.LineAlignment` | — | — |
| `defaultStyle` | `Engine.TextStyle` | — | — |
| `styleOrder` | `string[]` | — | — |
| `styles` | `any` | — | — |
| `glow` | `Engine.TextGlowConfig` | — | — |
| `gradient` | `Engine.TextGradientConfig` | — | — |

## PlainText

**Hérite de :** `Engine.ControlBase`

Contrôle de texte UTF-8 à style unique, adossé à `Engine.PlainTextConfig`.

`PlainText` et `RichText` mettent en cache leurs effets de lueur et de dégradé précalculés. La mise à jour via `setColour`, la couleur de présentation ou l’opacité module directement l’effet en cache — y compris les portions de texte enrichi, les contours, la lueur et le dégradé — sans le reconstruire. Changer le texte (`setString`) ou l’échelle d’affichage invalide le cache, qui est reconstruit au dessin suivant.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getConfig` | — | `Engine.PlainTextConfig` | Pure. |
| `getCharacterSize` | — | `int` | Pure. |
| `setString` | `text: string` | — | — |
| `getString` | — | `string` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `setColour` | `colour: sf.Color` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## RichText

**Hérite de :** `Engine.ControlBase`

Contrôle de texte multi-style à balises, adossé à `Engine.RichTextConfig`. Partage les règles de mise en cache des effets de lueur et de dégradé décrites sous [PlainText](#plaintext).

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getConfig` | — | `Engine.RichTextConfig` | Pure. |
| `setString` | `text: string` | — | — |
| `getString` | — | `string` | Pure. |
| `setColour` | `colour: sf.Color` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## Window

**Hérite de :** `Engine.SpriteBase`

Contrôle visuel d’apparence de fenêtre découpée en 9 parties. `repeated` répète l’arrière-plan en mosaïque lorsqu’il vaut `true` et l’étire lorsqu’il vaut `false` ; les bordures se répètent toujours en mosaïque entre les coins. Les popups `DropBox` utilisent les mêmes règles d’apparence de fenêtre.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2u` | Pure. |
| `resize` | `size: sf.Vector2u` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image`, `repeated: bool` | — | — |