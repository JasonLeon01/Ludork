# Exemples de Controller pour l’UI déclarative

Ces exemples construisent pas à pas une fenêtre d’inventaire au-dessus d’une ressource UI JSON existante. Voir [Processus de création de l’UI déclarative](<Processus de création.md>) pour la propriété des fichiers et les étapes d’export.

## Commencer avec le modèle inchangé

Créez `Scripts/Source/Windows/WindowInventory.lua` pour un `Inventory.json` existant :

```lua
local Ui = require("Internal.UIBase.Ui")
local InventoryView = require("Internal.UI.Inventory")

local Controller = {}

return Ui.DefineWindow(InventoryView, Controller)
```

Créez et montez la fenêtre depuis la scène qui la possède :

```lua
local WindowInventory = require("Source.Windows.WindowInventory")

local window = WindowInventory.new():mount(uiManager)
```

La fenêtre affiche le contenu et les dimensions définis dans le modèle. Conservez une référence sur le propriétaire et appelez `window:dispose()` à la fin de sa durée de vie.

## Remplacer le contenu et réagir à un champ

Supposez que `Inventory.json` contienne `WindowFrame`, `Content`, les ressources partagées `WindowChrome` et `WindowPauseMark`, ainsi que des nœuds `Engine.PlainText` nommés `Title` et `Count`. Ajoutez la logique métier dans le même module de fenêtre :

```lua
local LocaleCore = require("Source.Locale.Core")
local Ui = require("Internal.UIBase.Ui")
local InventoryView = require("Internal.UI.Inventory")
local WindowBase = require("Internal.UIBase.WindowBase")

---@class Source.Windows.WindowInventory.Controller
local Controller = {}

Controller.windowOptions = { centered = true, returnButton = true }

function Controller:init(inventory)
    self.model = inventory
    self.view:setText("Title", LocaleCore.ApplyStringLocaleFormat("INVENTORY_TITLE"))
    self:watch(inventory, "count", Controller.updateCount)
end

function Controller:updateCount(count)
    self.ui.controls.Count:setString(tostring(count or 0))
end

function Controller:onReturn()
    self.host:hideImmediate()
end

return Ui.DefineWindow(InventoryView, Controller, WindowBase)
```

`watch` affiche immédiatement le `count` courant et met à jour le libellé chaque fois que le champ change :

```lua
local WindowInventory = require("Source.Windows.WindowInventory")

local inventoryModel = { count = 3 }
local window = WindowInventory.new(inventoryModel):mount(uiManager)
inventoryModel.count = 4
```

Le texte passe à `4` sans appel manuel à `refresh`. Pour réagir aux changements de langue au runtime, déplacez la mise à jour du titre dans `refresh` et enregistrez l’événement de langue dans `refreshEvents`.

### Déclarer les membres métier une seule fois

Écrivez à la main `Scripts/stub/Source/Windows/WindowInventory.d.lua` avec uniquement le Controller privé et ses types métier :

```lua
---@meta

---@class InventoryModel
---@field count integer

---@class Source.Windows.WindowInventory.Controller: Internal.UIBase.UiController
---@field host Source.Windows.WindowInventory
---@field ui Internal.UI.Inventory
---@field model InventoryModel
local Controller = {}

---@param inventory InventoryModel
function Controller:init(inventory) end

---@param count integer | nil
function Controller:updateCount(count) end

function Controller:onReturn() end
```

Exécutez `ludork-toolchain assets ui-assets generate <project-root>` pour générer la déclaration publique de la fenêtre. Les appelants font un `require` de `Source.Windows.WindowInventory` ; `Source.Windows.WindowInventory.Controller` est un type privé, pas un module.

## Lier un callback natif

Les Controllers de ligne indépendants utilisent `Ui.Define(RowView, RowController)` et `RowController.new(model, ui?)`. Liez les callbacks des contrôles natifs dans `bind` :

```lua
function SettingRowController:bind()
    self.ui.controls.DropBox:setItems(self.model.items)
    self.ui.controls.DropBox:setOnSelectedIndexChanged(self:bindCallback(SettingRowController.onSelectedIndexChanged))
end

function SettingRowController:onSelectedIndexChanged(index)
    self.model:setSelectedIndex(index)
end
```

Passez la méthode de classe non liée à `bindCallback` ; l’enveloppe fournit `self` et devient inerte après la libération du Controller. Voir [Observer les champs du modèle de données et lier les callbacks](<Contrat du runtime.md#observer-les-champs-du-modèle-de-données-et-lier-les-callbacks>).

## Ajouter un comportement aux Views enfants existantes

Lorsque le JSON parent embarque une ressource enfant nommée `DetailsAsset`, enveloppez-la dans sa classe de fenêtre depuis le Controller parent :

```lua
local WindowDetails = require("Source.Windows.WindowDetails")

function Controller:init(inventory)
    self.details = self:createChild("DetailsAsset", WindowDetails, inventory)
end
```

`createChild` réutilise `self.ui.assets.DetailsAsset` et sa disposition déclarée, et la View parente est responsable de la libération de la fenêtre enfant.

Les lignes fixes indépendantes utilisent directement leur module Controller autonome :

```lua
local ItemRowController = require("Source.Windows.WindowInventory.ItemRow.Controller")

local row = ItemRowController.new(itemModel, self.ui.assets.ItemRow)
row:prepare()
```

## Remplir les lignes dépendant du modèle de données

Liez un `ItemList` de longueur variable à `self.model.items` :

```lua
function Controller:init(model, ui)
    super(Controller, self).init(model, ui)
    self.rows = self:createCollection(self.ui.controls.ItemList, ItemRowController)
end

function Controller:refresh()
    self.rows:clear()
    for _, item in ipairs(self.model.items) do
        self.rows:add(item)
    end
    self.rows:layout()
end
```

Cet extrait montre un Controller `Ui.Define` indépendant. Dans un Controller `Ui.DefineWindow`, créez la collection dans l’`init(...)` métier sans appeler `super`, car la factory de fenêtre construit la View avant `init`. Chargez `ItemRowController` avec les imports de premier niveau du module.

La collection remplace les enfants d’aperçu déclarés et met automatiquement les lignes en réserve entre les `clear` et les `add` — les Controllers de ligne n’appellent jamais `Pool` directement. Voir [Collections dynamiques](<Contrat du runtime.md#collections-dynamiques>) pour les règles de réutilisation et de libération.

## Publier des mises à jour

Appelez `WindowInventory.Publish(payload)` pour notifier chaque Controller actif et préparé via le canal `EventBus` de la ressource. Redéfinissez `onViewUpdate(payload)` pour mettre à jour l’état avant l’actualisation et le recalcul de disposition, et ajoutez au besoin des événements comme les changements de langue à `refreshEvents`. Les Controllers de ligne et de scène indépendants exposent `Publish` via `Ui.Define` ; les instances de View sans Controller ne s’abonnent pas.
