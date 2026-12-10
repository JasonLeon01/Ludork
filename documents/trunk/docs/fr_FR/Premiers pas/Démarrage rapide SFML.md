# Démarrage rapide SFML

SFML fournit les types de graphisme, d’audio, de fenêtre, d’entrée et de géométrie de Ludork. LuaSF l’expose sous la forme de la table globale `sf`, disponible pour les scripts du projet sans `require`.

## Documentation officielle

Consultez la [référence de l’API SFML 3.1.0](<https://www.sfml-dev.org/documentation/3.1.0/>) pour le détail des membres et les [tutoriels 3.1](<https://www.sfml-dev.org/tutorials/3.1/>) pour les concepts graphiques et audio. Ludork embarque **SFML 3.1.0** ; SFML 2 utilise un style de constructeur différent.

## Ce que Ludork fournit et ce que SFML fournit

Utilisez `sf` pour les valeurs et les ressources graphiques ; utilisez `Engine`, `GlobalCore` et `GlobalFunctions` pour les cartes, les acteurs, les Blueprint, les scènes, l’UI et les données du projet. Le runtime possède la fenêtre, la boucle d’images et l’arbre UI ; le dessin du projet passe donc normalement par les contrôles d’Engine et les scènes plutôt que par un `sf.RenderWindow` distinct.

## La table sf

`sf` contient des classes, des énumérations et des fonctions utilitaires :

| Groupe `sf` | Membres |
|---|---|
| Vecteurs et matrices | `sf.Vector2i`, `sf.Vector2u`, `sf.Vector2f`, `sf.Vector2b`, `sf.Vector3i`, `sf.Vector3u`, `sf.Vector3f`, `sf.Vector3b`, `sf.Vector4i`, `sf.Vector4f`, `sf.Vector4b`, `sf.Mat3`, `sf.Mat4`, et les alias GLSL `sf.Vec2`, `sf.Vec3`, `sf.Vec4`, `sf.Ivec2`, `sf.Ivec3`, `sf.Ivec4`, `sf.Bvec2`, `sf.Bvec3`, `sf.Bvec4` |
| Géométrie | `sf.Color`, `sf.IntRect`, `sf.FloatRect`, `sf.Angle`, `sf.Time`, `sf.Transform` |
| Graphisme | `sf.Texture`, `sf.Image`, `sf.Font`, `sf.Text`, `sf.Shader`, `sf.RenderStates`, `sf.RenderTarget`, `sf.RenderTexture`, `sf.RenderWindow`, `sf.VertexArray`, `sf.VertexBuffer`, `sf.Vertex`, `sf.Shape`, `sf.CircleShape`, `sf.ConvexShape`, `sf.RectangleShape`, `sf.Sprite`, `sf.View` |
| Audio | `sf.SoundBuffer`, `sf.Sound`, `sf.Music`, `sf.SoundStream`, `sf.SoundSource`, `sf.Listener`, `sf.SoundRecorder`, `sf.SoundChannel`, `sf.PlaybackDevice` |
| Fenêtre et entrées | `sf.Keyboard`, `sf.Mouse`, `sf.Joystick`, `sf.Touch`, `sf.Sensor`, `sf.Clipboard`, `sf.Cursor`, `sf.VideoMode`, `sf.Event` et ses variantes `sf.Event_*` |
| Système | `sf.Clock`, `sf.sleep`, `sf.Version`, `sf.InputStream`, `sf.FileInputStream`, `sf.MemoryInputStream` |
| Réseau | `sf.IpAddress`, `sf.Dns`, `sf.Http`, `sf.Ftp`, `sf.Sftp`, `sf.TcpSocket`, `sf.TcpListener`, `sf.UdpSocket`, `sf.SocketSelector`, `sf.Packet` |

Les fonctions utilitaires se trouvent directement sur `sf` : `sf.seconds`, `sf.milliseconds` et `sf.microseconds` construisent un `sf.Time`, tandis que `sf.degrees` et `sf.radians` construisent un `sf.Angle`. Les modes de fusion nommés tels que `sf.BlendAlpha` et `sf.BlendAdd` sont aussi des champs de `sf`.

## Types de valeurs

Les valeurs géométriques sont des userdata natifs, distincts des tables Lua et des conteneurs Standard.

Construisez-les avec `new` :

```lua
local cell = sf.Vector2i.new(4, 7)
local speed = sf.Vector2f.new(1.5, -2.5)
local limit = sf.Vector2u.new(640, 480)
local tint = sf.Color.new(255, 255, 255, 128)
local area = sf.IntRect.new(0, 0, 32, 32)
```

`x` et `y` sont des champs lisibles et modifiables, et `Vector3*` et `Vector4*` ajoutent `z` et `w` :

```lua
local position = sf.Vector2i.new(0, 0)
position.x = position.x + 1
position.y = 4

local amount = sf.Vector3f.new(1.0, 0.5, 0.0)
local offset = sf.Vector4f.new(0.0, 0.0, 0.5, 1.0)
```

Les vecteurs à deux dimensions prennent en charge l’arithmétique :

```lua
local start = sf.Vector2f.new(64.0, 64.0)
local step = sf.Vector2f.new(16.0, 0.0)

local moved = start + step * 2.0   -- Vector2f(96, 64)
local isSame = moved == sf.Vector2f.new(96.0, 64.0) -- true
```

- **Opérateurs :** Les vecteurs 2D prennent en charge `+`, `-`, le `-` unaire et `==`, ainsi que `*` et `/` avec un nombre scalaire. Les comparaisons d’ordre telles que `<` ne sont pas définies, et la multiplication vecteur par vecteur est une méthode plutôt qu’un opérateur.
- **Méthodes :** Les trois types `Vector2` fournissent `lengthSquared`, `perpendicular`, `dot`, `cross`, `componentWiseMul`, `componentWiseDiv` et `unpack` (qui renvoie les composantes sous forme de valeurs séparées). `sf.Vector2f` ajoute `length`, `normalized`, `angle`, `angleTo`, `rotatedBy` et `projectedOnto`, qui travaillent en `sf.Angle` plutôt qu’en degrés.

`sf.Vector2f.new` accepte aussi une longueur et un `sf.Angle`, ce qui construit le vecteur à partir de coordonnées polaires :

```lua
local forward = sf.Vector2f.new(1.0, sf.degrees(90)) -- Vector2f(0, 1)
```

### Couleurs, rectangles et temps

`sf.Color` contient `r`, `g`, `b` et `a` dans la plage 0–255. Le constructeur à quatre arguments prend le rouge, le vert, le bleu et l’alpha, et les formes plus courtes utilisent des valeurs par défaut pour les composantes omises :

```lua
local solid = sf.Color.new(32, 96, 160)
local veil = sf.Color.new(0, 0, 0, 160)
```

Les couleurs prédéfinies sont des champs de `sf.Color` : `Black`, `White`, `Red`, `Green`, `Blue`, `Yellow`, `Cyan`, `Magenta` et `Transparent`. `toInteger` renvoie la valeur 32 bits empaquetée. `sf.Color` ne définit aucun opérateur : elle ne peut donc pas être additionnée ni comparée directement ; lisez et comparez plutôt ses composantes.

`sf.IntRect.new` et `sf.FloatRect.new` prennent une position et une taille, ou quatre nombres. Les deux derniers nombres sont la largeur et la hauteur, et non le coin inférieur droit :

```lua
local tile = sf.IntRect.new(sf.Vector2i.new(0, 0), sf.Vector2i.new(32, 32))
local same = sf.IntRect.new(0, 0, 32, 32)
local sub = sf.IntRect.new(32, 0, 32, 32)

local origin = tile.position      -- Vector2i(0, 0)
local height = tile.size.y        -- 32
local inside = tile.contains(sf.Vector2i.new(16, 16)) -- true
local overlap = tile.findIntersection(sub) -- un sf.IntRect, ou nil, lorsque les rectangles ne se chevauchent pas
```

`sf.Angle` représente une rotation plutôt qu’un nombre brut ; passez donc les valeurs par `sf.degrees` ou `sf.radians` :

```lua
local facing = sf.degrees(90)
local radians = sf.radians(math.pi / 2)

local degrees = facing.asDegrees()
local wrapped = sf.degrees(450).wrapSigned().asDegrees() -- 90
```

`wrapSigned` normalise dans `[-180°, 180°)` et `wrapUnsigned` dans `[0°, 360°)` ; les angles non normalisés sont également valides. `sf.Angle.new()` et `sf.Angle.Zero` valent tous deux zéro.

`sf.Time` représente une durée construite avec `sf.seconds`, `sf.milliseconds` ou `sf.microseconds` :

```lua
local cooldown = sf.seconds(0.75)

local milliseconds = cooldown.asMilliseconds() -- 750
```

`sf.Time.new()` vaut zéro, et `sf.sleep` suspend le thread appelant pendant la durée indiquée.

## Types d’objets

Les objets graphiques reproduisent la hiérarchie d’héritage de SFML en Lua :

```text
sf.Drawable
sf.Transformable
sf.Shape : sf.Drawable, sf.Transformable
sf.CircleShape, sf.ConvexShape, sf.RectangleShape : sf.Shape
sf.Sprite : sf.Drawable, sf.Transformable
sf.Text : sf.Drawable, sf.Transformable
```

Chaque `sf.Transformable` expose `setPosition` et `getPosition` (`sf.Vector2f`), `setRotation` et `getRotation` (`sf.Angle`), `setScale` et `getScale`, `setOrigin` et `getOrigin` (`sf.Vector2f`), ainsi que `move`, `rotate`, `scale` et `getTransform`.

```lua
local cell = sf.RectangleShape.new(sf.Vector2f.new(32.0, 32.0))

cell:setPosition(sf.Vector2f.new(64.0, 64.0))
cell:setOrigin(sf.Vector2f.new(16.0, 16.0))
cell:setRotation(sf.degrees(45))
cell:setScale(sf.Vector2f.new(2.0, 2.0))
cell:move(sf.Vector2f.new(8.0, 0.0))

local bounds = cell:getGlobalBounds()
```

`sf.RectangleShape.new` prend une taille, `sf.CircleShape.new` prend un rayon et un nombre de points, `sf.ConvexShape.new` prend un nombre de points et `sf.Text.new` prend une police, une chaîne et une taille de caractères. Les formes fournissent aussi `setFillColor` et `setOutlineColor` (`sf.Color`), ainsi que `setOutlineThickness` (nombre).

Les classes de base abstraites (`sf.Drawable`, `sf.Shape`, `sf.RenderTarget`, `sf.InputStream`, `sf.SoundSource`, `sf.SoundStream`, `sf.SoundRecorder`, `sf.SoundFileReader`, `sf.SoundFileWriter` et `sf.Socket`) existent sous forme de tables sans `new` et ne peuvent pas être construites directement. Construisez plutôt une sous-classe concrète et considérez la classe de base comme le type de paramètre ou de retour.

`sf.Drawable` est la seule base que Lua peut implémenter directement : `sf.LuaDrawable.new(drawCallback)` crée un drawable dont `draw` s’exécute en Lua.

Les événements suivent ce schéma en sens inverse : les types de charge utile tels que `sf.Event_Closed` et `sf.Event_Resized` sont constructibles, tandis que `sf.Event.new` exige l’un d’eux comme argument. Le code du projet reçoit normalement les événements au lieu de les construire.

## Utiliser SFML dans un projet

Les positions, les tailles et les rectangles traversent l’API d’Engine sous forme de valeurs `sf` ; la conversion entre coordonnées de cellule et positions dans le monde utilise donc l’arithmétique vectorielle ordinaire :

```lua
local Engine = require("Engine")
local MapNodes = require("GlobalFunctions.GameMap")

local CELL_SIZE = Engine.GetCellSize()

local function cellToWorld(cellX, cellY)
    return sf.Vector2f.new(cellX * CELL_SIZE, cellY * CELL_SIZE)
end

local player = MapNodes.GetPlayer()
if player ~= nil then
    local position = player:getPosition()
    local cell = sf.Vector2i.new(
        math.floor(position.x / CELL_SIZE),
        math.floor(position.y / CELL_SIZE)
    )
end
```

Vérifiez le type déclaré avant de passer une valeur : une API qui attend `sf.Vector2f` rejette `sf.Vector2i`, un `tuple` Standard ou une table ordinaire, sans convertir entre eux.

JSON et les métadonnées stockent des données pures, tandis que les valeurs `sf` sont des userdata natifs ; la conversion est donc explicite. Le codec de sauvegarde du projet Game écrit un `sf.Vector2i` sous la forme `{ x, y }` et le reconstruit au chargement, et son normaliseur d’enregistrements transforme `sf.Vector2i`, `sf.Vector3i`, `sf.IntRect`, `sf.FloatRect` et `sf.Color` en tableaux numériques. Stockez les composantes brutes pour les destinations de données et reconstruisez la valeur `sf` à l’endroit où elle est utilisée.

## Pour aller plus loin

`Scripts/stub/LuaSF.d.lua` fournit les déclarations Lua complètes et les commentaires SFML indexés par EmmyLua pour la complétion et le survol. Les noms de membres et l’ordre des paramètres suivent de près la référence C++ officielle de SFML liée ci-dessus.