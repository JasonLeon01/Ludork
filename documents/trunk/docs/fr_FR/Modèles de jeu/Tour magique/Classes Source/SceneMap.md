# Source.Scenes.SceneMap

`Source.Scenes.SceneMap` est la scène de carte commune à tous les modèles de jeu. Dans Vide, elle hérite de `Source.Scenes.MapSceneBase`, charge la carte et le joueur et propose les fenêtres de sauvegarde et de chargement. Son implémentation dans Tour magique ajoute les déplacements, dialogues, boutiques, tutoriels et l’interface de carte. Les méthodes et fenêtres supplémentaires ci-dessous appartiennent à Tour magique.

**Source des métadonnées :** `Scripts/Source/Scenes/SceneMap_meta.lua`

## Scene

**Héritage :** `Source.Gameplay.GameplayScene` → `Source.Scenes.MapSceneBase` (voir le [contrat GameplayScene](<Gameplay.md#gameplayscene>)).

`SceneMap` est le point d’entrée public du gameplay et possède les `inst` et `player` actuels. `getGameInstance()`, `getPlayer()` et `getGameMap()` lisent les objets actuels. La scène coordonne le cycle de vie et l’ordre d’exécution par image, le blocage des entrées de la carte, les requêtes de Game Over, les tutoriels et l’actualisation de la langue. Elle crée directement le HUD et le titre de région (Region Title) ; les fenêtres facultatives suivent [Fenêtres, menus, entrées et contrôles](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md>).

La scène de Tour magique utilise les services suivants. Sa session de carte étend le cycle de vie commun pour gérer les déplacements entre étages et leurs aperçus.

| Module | État et responsabilité |
|---|---|
| `Source.Mota.MapSession` | Carte chargée, chemin de carte, région, constructeur de carte et transferts en attente ; remplacement de carte, résolution de destination, aperçus d’étage et commandes de persistance. |
| `Source.Mota.FloorPreparation` | Sur les plateformes natives, prépare les données, le terrain et les demandes de textures d’au plus deux étages ordinaires voisins à la racine des cartes, en ne construisant les acteurs qu’après l’acceptation d’un transfert par escalier. |
| `Dialogue` | Fenêtre de message, opération active, voix, restauration du déplacement et instantanés de langue des dialogues. |
| `Windows` | Autres fenêtres facultatives, groupes de focus, opérations de fenêtre, restauration du déplacement et requêtes différées de menu et de sauvegarde. |
| `Environment` | Paramètres audio et panorama de la carte, restauration au retour dans la scène et transitions de lumière ambiante du monde. |

La scène passe les objets actuels aux composants ou les expose par des getters et des commandes. Les composants gardent leur état privé séparé ; les scripts de gameplay utilisent les points d’entrée de la scène.

Le chargement d’une carte ordinaire lie la scène et l’identité de la carte actuelle, restaure le terrain et les enregistrements d’acteurs, puis lie le joueur et exécute le `onCreate` des acteurs survivants. Le remplacement de carte et la destruction de la scène libèrent les abonnements ConditionalActor de la carte quittée sans distribuer de destruction d’acteur ni modifier les enregistrements persistants, et la session libère les données d’étages inutilisées tout en annulant les demandes en cours lors d’un changement de carte ou à la sortie de la scène.

Pendant un transfert par escalier sur plateforme native, la session de carte suspend le ramasse-miettes automatique de Lua pour chaque tranche de construction d’étage et le rétablit avant de rendre la main (y compris en cas d’erreur), puis fait progresser la collecte par petites étapes après la présentation des images du fondu enchaîné ; si le ramasse-miettes était déjà arrêté, il le reste.

### Fonctions et événements

Les méthodes d’instance omettent le receveur implicite `self` (`Source.Scenes.SceneMap`, classe de métadonnées `Scene`), que les nœuds Blueprint exposent comme première broche cible.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getGameMap` | — | `gameMap: Global.GameMap` | Pure. Renvoie la `GameMap` chargée ou une `WorldGameMap` compatible. |
| `openPlayerName` | — | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre la fenêtre de renommage du joueur. |
| `showMessage` | `name: string`, `message: string`, `refActor: Engine.Actor`, `localeArgs: Dict[string, any] = {}` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). |
| `showSelection` | `name: string`, `options: string[]`, `refActor: Engine.Actor`, `allowCancel: bool = true`, `localeArgs: Dict[string, any] = {}` | `Engine.AsyncOperation` | Latent. Branches : `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `applyLoadedGame` | `inst: Source.GameInstance` | — | Relie le joueur, le HUD et les fenêtres depuis `inst` et force un rechargement de la carte. Sortie d’exécution par défaut. |
| `showEnemyBook` | — | — | Ouvre la fenêtre du manuel des monstres. Sortie d’exécution par défaut. |
| `showFloorTeleporter` | — | — | Ouvre la fenêtre du téléporteur d’étage. Sortie d’exécution par défaut. |
| `showShopRecords` | — | — | Ouvre la liste des boutiques visitées (les appelants Lua reçoivent un booléen indiquant si elle s’est ouverte). Sortie d’exécution par défaut. |
| `openMenu` | — | — | Ouvre le menu en jeu. Sortie d’exécution par défaut. |
| `recordAddedActor` | `actor: Engine.Actor` | — | Enregistre un acteur racine doté d’un tag de carte. Les enfants rattachés sont ignorés. Sortie d’exécution par défaut. |
| `recordActorPosition` | `actor: Engine.Actor`, `position: sf.Vector2i = nil` | — | Enregistre la position actuelle de l’acteur, ou la `position` explicite lorsqu’elle est fournie. Sortie d’exécution par défaut. |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | Consigne la destruction et laisse l’acteur en jeu. Sortie d’exécution par défaut. |

### Opérations de script et cycle de vie

`showShopRecords()` ouvre la [liste des boutiques visitées](<../Fenêtres, HUD et boutiques.md#boutiques-visitées>) dans les mêmes conditions que `V` et renvoie un booléen Lua indiquant si elle s’est ouverte. `openShop(buyItemIDs, canSell, actor?)` accepte un acteur de boutique facultatif pour l’enregistrement ; les appels directs à la scène fournissent cet acteur explicitement.

Les opérations renvoyées par `showMessage` et `showSelection` sont décrites dans [Dialogue](<../Fonctions de nœud/Dialogue.md#attente-et-résultats-en-lua>). Les opérations de renommage et de boutique (`openPlayerName`, `openShop` et `openAttrShop`) suivent [Mota](<../Fonctions de nœud/Mota.md>).

`showVoiceMessage(name, message, voiceFileName, refActor, minDistance, spatial)` est aussi disponible en Lua. Avec `spatial = true`, elle positionne la voix sur `refActor` et passe `minDistance` au gestionnaire audio ; avec `false`, la voix n’est pas spatialisée. Même avec `spatial = false`, `refActor` positionne la fenêtre de message.

Les wrappers Lua qui fournissent des valeurs de formatage locales au nœud peuvent appeler `showMessageWithContext`, `showSelectionWithContext` ou `showVoiceMessageWithContext`. Chacun prend les arguments de la méthode ordinaire correspondante, suivis de `localVars: table<string, any>`, copié au démarrage du dialogue, et renvoie le même `Engine.AsyncOperation`. Les méthodes ordinaires de la scène et les nœuds Scene capturent leur contexte de nœud actif avant de déléguer. Les méthodes `WithContext` n’ont pas de nœuds Blueprint.

La sortie de scène, la destruction et le remplacement de carte annulent les tutoriels, dialogues, boutiques, fenêtres de nom de joueur et minuteries de scène inachevés, ferment les fenêtres et libèrent les blocages d’entrées. Ils ferment aussi la liste des boutiques visitées et libèrent son acteur de boutique distant. Les opérations enregistrées sur les acteurs de la carte quittée, y compris les déplacements et les portes, sont également annulées. Les tâches Lua en attente et les événements Blueprint s’arrêtent sans exécuter les instructions suivantes ni les sorties de fin.

La sortie et la destruction de la scène abandonnent aussi les requêtes différées de menu, de sauvegarde/chargement et de sauvegarde rapide, ainsi que les transferts de carte en file. L’annulation d’un transfert en file libère son arrière-plan gelé et restaure le déplacement du joueur capturé par cette requête. `applyLoadedGame(inst)` et `applyPrimaryPlayer()` annulent les interactions sortantes et les requêtes en attente avant de relier le joueur, le HUD et les fenêtres existantes, puis forcent un rechargement de la carte. La restauration du déplacement cible donc le joueur sortant plutôt que de modifier l’état de déplacement du joueur nouvellement lié.

Empiler une autre scène arrête les BGM/BGS de la carte et efface la météo et le panorama. Lors de `SceneManager.popScene()`, les BGM/BGS et la météo de la scène quittée sont effacés, puis l’audio et le panorama configurés de la carte sont réappliqués. Les cartes ordinaires utilisent les paramètres capturés au chargement ; les mondes suivent les [règles d’environnement des mondes composites](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Ressources, audio, vidéo et effets.md#environnement-de-monde-composite>). La musique redémarre avec les réglages de décalage et de point de boucle du filtre de la carte plutôt qu’à sa position de lecture précédente. Les modifications temporaires de la musique, des filtres, de la météo et du panorama par script ne sont pas restaurées.

La carte, les acteurs, le brouillard et les transitions de lumière ambiante restent vivants. Le retour ne recharge pas la carte et ne répète pas le `onCreate` des acteurs.

### Comportement en monde composite

`getGameMap` renvoie une `Global.GameMap` ou une `WorldGameMap` compatible. `gotoMapAndPos` accepte soit des coordonnées du monde pour un manifeste, soit des coordonnées locales pour un enfant placé, et enregistre le manifeste comme carte du joueur principal. `blockTransition` ignore le masque, mais pas les vérifications de disponibilité de la cible.

Les enregistrements d’acteurs du monde utilisent le manifeste. Le terrain utilise les chemins des enfants et les cellules locales. `recordActorPosition` met à jour la région d’appartenance des racines uniquement. Enregistrer [la position d’un enfant](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>) laisse sa racine dans sa région. Son entrée facultative `position` vaut `nil` par défaut, ce qui enregistre la position actuelle de l’acteur ; un `sf.Vector2i` explicite enregistre cette position à la place. Pour un tag de carte ordinaire, `recordDestroyedActorTag` libère les abonnements aux conditions de l’arbre résident correspondant et écarte cet arbre sans charger de région absente. Pour un enfant du joueur, l’appel consigne la destruction pour le membre actif et conserve les abonnements et l’instance en jeu. `recordDestroyedActor` se limite à consigner la destruction.
