# GlobalFunctions.Mota

`GlobalFunctions.Mota` regroupe les nœuds de Tour magique pour le manuel des monstres, les étages, la téléportation, les boutiques, les tutoriels, le nom du joueur et la fin de partie.

**Source des métadonnées :** `Scripts/GlobalFunctions/Mota_meta.lua`

## Mota

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `OpenMonsterBook` | — | — | Ouvre la fenêtre du manuel des monstres sur la `SceneMap` active. |
| `OpenFloorTeleporter` | — | — | Ouvre la fenêtre du téléporteur d’étage sur la `SceneMap` active. |
| `GetCurrentRegion` | — | `region: string` | Pure. Renvoie l’identifiant de la région active. |
| `SetCurrentRegion` | `region: string` | — | Définit l’identifiant de la région active sur la `GameInstance` actuelle. |
| `CenterSymmetricTeleport` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Tente une téléportation par symétrie centrale sur la carte actuelle. |
| `GoUpstairsSamePos` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Téléporte d’un étage vers le haut sur la même tuile de la carte. |
| `GoDownstairsSamePos` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Téléporte d’un étage vers le bas sur la même tuile de la carte. |
| `GameOver` | — | — | Déclenche la séquence de Game Over. |
| `ShowTutorial` | `key: string` | `Engine.AsyncOperation` | Latent. Branche : `Finished` (`true`). Affiche le tutoriel configuré pour `key`. |
| `RecordTelepoint` | `mapPath: string = ""`, `x: int = 0`, `y: int = 0`, `tag: string = ""` | — | Enregistre une destination de téléporteur d’étage sur `mapPath`. |
| `OpenPlayerName` | — | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre la fenêtre de renommage du joueur. |
| `OpenShop` | `items: string[] = {}`, `canSell: bool = true`, `actor: Engine.Actor = nil` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’objets. |
| `OpenAttrShop` | `actor: Engine.Actor`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’attributs pour `actor`. |
| `OpenAttrShopByTag` | `actorTag: string = ""`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’attributs pour l’acteur correspondant à `actorTag`. |

### Acteurs de boutique

`OpenShop(items, canSell, actor?)` utilise son acteur facultatif pour identifier une visite de boutique. Lorsqu’il est omis dans un Blueprint, le nœud utilise le propriétaire du graphe actuel si celui-ci est un acteur. Les appelants Lua directs fournissent l’acteur de boutique comme troisième argument pour enregistrer l’ouverture. `OpenAttrShop` utilise son argument `actor`, et `OpenAttrShopByTag` résout cet acteur sur la carte actuelle. Un acteur sans identité de carte ne crée pas d’enregistrement. Ces nœuds se terminent avec `Closed` ; voir [Boutiques visitées](<../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#boutiques-visitées>) pour le comportement d’enregistrement et d’accès à distance.

La fermeture de la boutique termine l’opération avec `true` après l’animation. Rouvrir la boutique remplace l’opération.

### OpenMonsterBook

`OpenMonsterBook()` ouvre le manuel des monstres de la carte actuelle lorsque le joueur le possède et que la scène autorise l’ouverture d’une fenêtre superposée.

### Tutoriels

`ShowTutorial(key)` affiche le guide configuré et se termine avec `true` après confirmation. Les requêtes en attente pour la même clé partagent une opération, même si la clé a déjà été enregistrée ; sinon, les clés déjà enregistrées se terminent immédiatement. Les clés différentes font la queue dans l’ordre, et les clés inconnues lèvent une erreur.

Lorsqu’une requête arrive en tête de la file, un texte localisé vide (`""`) saute la présentation et l’enregistrement et se termine par `Finished`. Les règles d’enregistrement sont décrites dans [Sauvegardes](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#sauvegardes>).

Les Blueprints choisissent les clés de tutoriel et leur ordre ; voir [Introduction de carte](<../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#introduction-de-carte>) pour la configuration de `Map_01`.

### OpenPlayerName

`OpenPlayerName()` ouvre la fenêtre de renommage du joueur principal. `Closed` reprend après l’animation de fermeture, que le renommage soit confirmé ou annulé. Les requêtes répétées pendant que la fenêtre est ouverte partagent une opération.
