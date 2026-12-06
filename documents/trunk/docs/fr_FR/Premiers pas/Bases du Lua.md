# Bases du Lua

Ludork exécute Lua 5.5. Ce guide présente la syntaxe et le comportement à l’exécution qui diffèrent du C ; consultez [Ludork Lua avancé](<Ludork Lua avancé.md>) pour les extensions Standard de Ludork et [Démarrage rapide SFML](<Démarrage rapide SFML.md>) pour les types graphiques et géométriques.

## Fichiers, commentaires et variables locales

Les fichiers Lua portent l’extension `.lua`, et les commentaires s’écrivent avec `--` ou `--[[ ... ]]`. Déclarez les variables locales avec `local` ; les variables non initialisées valent `nil`.

```lua
-- Une ligne
local playerName = "Hero"
local level, alive, target = 1, true, nil
```

Les valeurs Lua appartiennent à huit catégories intégrées : `nil`, les booléens, les nombres, les chaînes, les fonctions, les tables, les userdata et les threads. `type(value)` renvoie le nom de cette catégorie ; les objets de l’application représentés par des tables ou des userdata indiquent leur catégorie Lua sous-jacente.

## Opérateurs

| Catégorie | Opérateurs |
|---|---|
| Arithmétique | `+`, `-`, `*`, `/`, `//`, `%`, `^` |
| Comparaison | `==`, `~=`, `<`, `<=`, `>`, `>=` |
| Logique | `and`, `or`, `not` |
| Chaînes | `..` pour la concaténation |
| Longueur | `#value` |

Lua ne considère que `nil` et `false` comme faux. Des valeurs telles que `0`, une chaîne vide (`""`) ou une table vide (`{}`) valent `true` dans une condition.

## Conditions

```lua
if health <= 0 then
    state = "defeated"
elseif health < maxHealth then
    state = "hurt"
else
    state = "healthy"
end
```

Utilisez des comparaisons explicites à `nil` lorsque l’absence doit être distinguée de `false`, de `0` ou d’une valeur vide.

## Tables

Une table sert de tableau, de dictionnaire ou d’enregistrement. Les indices de tableau commencent à 1.

```lua
local items = { "Key", "Potion" }
local player = {
    name = "Hero",
    hp = 100,
}

items[#items + 1] = "Gem"
player.hp = player.hp - 10
```

Affecter `nil` supprime une clé de la table. Gardez les tableaux denses : les trous rendent `#` peu fiable, et `ipairs` s’arrête au premier `nil`.

## Boucles

```lua
for index, item in ipairs(items) do
    useItem(index, item)
end

for key, value in pairs(player) do
    inspectValue(key, value)
end
```

Utilisez `ipairs` pour les tableaux denses et `pairs` pour les dictionnaires. Les boucles numériques (`for i = first, last, step do ... end`) incluent les deux bornes lorsque `step` les atteint ; les boucles `while` s’écrivent `while condition do ... end`.

## Fonctions et méthodes

Les fonctions sont des valeurs de première classe et peuvent renvoyer plusieurs résultats. Définissez les méthodes d’instance avec la syntaxe à deux-points, qui transmet comme `self` l’objet sur lequel la méthode est appelée.

```lua
local function clampHealth(value, maximum)
    return math.max(0, math.min(value, maximum))
end

local Character = {}

function Character:setHealth(value)
    self.health = clampHealth(value, self.maxHealth)
end

local value, found = findItem("Key")
```

`object:method(value)` équivaut à `object.method(object, value)`. Utilisez systématiquement la syntaxe à deux-points pour définir et appeler les méthodes d’instance.

## Modules

Un module est un fichier Lua qui renvoie sa valeur publique. Chargez-le avec `require` en indiquant son chemin sous `Scripts`, avec des points et sans l’extension `.lua`.

```lua
-- Scripts/Source/Score.lua
local Score = {}

function Score.Add(current, amount)
    return current + amount
end

return Score
```

```lua
local Score = require("Source.Score")

local total = Score.Add(10, 5)
```

L’ordre de chargement du projet et les conventions de `require` sont documentés dans [Runtime Lua et modules](<../Scripts Lua et Blueprint/Runtime Lua et modules.md>).

## Erreurs

Utilisez `assert(condition, message)` pour les préconditions requises et `error(message)` pour les échecs explicites. Les données de projet requises doivent échouer à leur source plutôt que de produire silencieusement un état partiel.