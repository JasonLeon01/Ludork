# GlobalFunctions.Container

`GlobalFunctions.Container` fournit des structures de boucle Blueprint ainsi que des nœuds de création, de recherche, de modification et de conversion en table pour les dictionnaires et les listes.

**Source des métadonnées :** `Scripts/GlobalFunctions/Container_meta.lua`

## Container

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `ForLoop` | `firstIndex: int = 0`, `lastIndex: int = 0`, `step: int = 1` | `index: int` | Loop (`ForLoop`). Branches : `LoopBody` (`__loop_body__`), `Completed` (`__loop_completed__`). |
| `ForEach` | `list_: Union[any[], _G.list]` | `element: any`, `index: int` | Loop (`ForEach`). Branches : `LoopBody` (`__loop_body__`), `Completed` (`__loop_completed__`). |
| `CreateDict` | — | `value: any` | Pure. Crée un dictionnaire vide. |
| `DictGet` | `dict_: any`, `key: any` | `value: any` | Pure. Lit la valeur enregistrée à `key`. |
| `DictAdd` | `dict_: any`, `key: any`, `value: any` | — | Insère ou met à jour `key` avec `value`. |
| `DictRemove` | `dict_: any`, `key: any` | — | Retire `key` du dictionnaire. |
| `DictClear` | `dict_: any` | — | Retire toutes les entrées du dictionnaire. |
| `DictContains` | `dict_: any`, `key: any` | `value: bool` | Pure. Indique si `key` existe dans le dictionnaire. |
| `TableToDict` | `table_: any` | `value: _G.dict` | Pure. Convertit une table Lua en `_G.dict`. |
| `DictToTable` | `dict_: _G.dict` | `value: any` | Pure. Convertit un `_G.dict` en table Lua. |
| `CreateList` | — | `value: any[]` | Pure. Crée une liste vide. |
| `ListGet` | `list_: Union[any[], _G.list, _G.tuple]`, `index: int = 0` | `value: any` | Pure. Lit l’élément à `index`. |
| `ListAppend` | `list_: Union[any[], _G.list]`, `value: any` | — | Ajoute `value` à la fin de la liste. |
| `ListExtend` | `list_: Union[any[], _G.list]`, `values: Union[any[], _G.list, _G.tuple]` | — | Ajoute tous les éléments de `values` à la liste. |
| `ListRemove` | `list_: Union[any[], _G.list]`, `index: int = 0` | — | Retire l’élément à `index`. |
| `ListFind` | `list_: Union[any[], _G.list]`, `value: any` | `index: int` | Pure. Trouve l’index de `value` dans la liste. |
| `ListClear` | `list_: Union[any[], _G.list]` | — | Retire tous les éléments de la liste. |
| `ListContains` | `list_: Union[any[], _G.list]`, `value: any` | `value: bool` | Pure. Indique si `value` est présent dans la liste. |
| `TableToList` | `table_: any[]` | `value: _G.list` | Pure. Convertit une table Lua en `_G.list`. |
| `ListToTable` | `list_: _G.list` | `value: any[]` | Pure. Convertit un `_G.list` en table Lua. |
