# Intégration de l’API h5mota

L’outil d’empaquetage WebGL et le runtime Lua de Ludork intègrent nativement l’[API créateur de h5mota](https://h5mota.com/creator/api/). Son activation ajoute le signalement des nouvelles parties, le suivi du temps de jeu au premier plan, la génération des métadonnées de difficulté et d’étages, ainsi que l’envoi des scores de victoire pour tous les modèles de jeu.

## Prérequis et identité du projet

- **Projet et cible :** exige un projet **C++ Source** empaqueté pour [WebGL](<Exécution, débogage et empaquetage.md#webgl>). L’intégration fonctionne indépendamment de Ludork Server.
- **Nom enregistré du jeu (`APP_NAME`) :** l’API transmet `APP_NAME` depuis `Scripts/Entry.lua` comme paramètre `name` de la plateforme ; cette valeur doit donc correspondre exactement au nom enregistré dans `/games/<APP_NAME>/` sur h5mota. Modifier `APP_NAME` change aussi le [répertoire des données utilisateur](<Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) sans migrer les sauvegardes existantes.
- **Sources de projet existantes :** les projets plus anciens doivent contenir le modèle d’hôte Web à jour (`Engine/PlatformHosts/Web/index.html` avec le marqueur de configuration h5mota, ainsi que `Engine/PlatformHosts/Web/main.js`). Exécutez `ludork-toolchain pack web-pack --check --enable-h5mota-api <project>` pour vérifier la prise en charge et les métadonnées avant de compiler.

## Activer et empaqueter pour WebGL

Activez l’intégration h5mota par l’un des trois points d’entrée d’empaquetage WebGL :

- **Éditeur :** ouvrez **Fichier → Empaqueter le projet**, sélectionnez **WebGL**, puis cochez **Activer l’API h5mota**. Cette case réservée à WebGL revient à l’état décoché à chaque ouverture de **Empaqueter le projet**.
- **Ligne de commande :** lancez d’abord **Exporter** dans l’éditeur, puis exécutez `ludork-toolchain pack web-pack --enable-h5mota-api <project> [dist]`. Ajoutez `--check --enable-h5mota-api` pour valider les prérequis, la prise en charge du projet et les métadonnées sans compiler.
- **MCP :** avec la permission `run` sous Windows ou macOS, appelez `ludork_project_start` avec `{"operation":"web-pack","enableH5motaApi":true}` (voir [Connecter des outils d’IA avec MCP](<Connecter des outils d’IA avec MCP.md#exécuter-un-projet>)).

### Fichiers empaquetés et tests locaux

Lorsque h5mota est activé, `index.html` charge d’abord le fichier d’entrée `main.js` (nom fixe en minuscules). Déployez [tout le contenu du dossier de sortie WebGL](<Exécution, débogage et empaquetage.md#webgl>), y compris `main.js` et le dossier `project/` généré le cas échéant (`project/data.js` et `project/floors.min.js`).

> **Avertissement :** comme le point d’envoi de h5mota accepte les requêtes inter-origines, tester localement un paquet activé avec un `APP_NAME` enregistré envoie de vraies statistiques et de vrais scores à h5mota tant que les requêtes réseau ne sont pas bloquées ou simulées.

## Configurer les difficultés et les métadonnées d’étages

L’outil d’empaquetage lit deux fichiers de projet facultatifs pour générer les métadonnées sous `project/` :

### Difficultés (`Data/Configs/H5Mota.json`)

Sans configuration de difficulté, le jeu signale un nom de difficulté vide et le code `0`. Pour déclarer des difficultés nommées, créez `Data/Configs/H5Mota.json` avec un tableau `difficulties` dont chaque élément définit un `name` unique non vide, un `title` non vide et un entier sûr `hard` :

```json
{
  "difficulties": [
    { "name": "Easy", "hard": 1, "title": "Facile" },
    { "name": "Normal", "hard": 2, "title": "Normal" }
  ]
}
```

- Lors de l’empaquetage, l’outil valide le schéma, vérifie l’unicité des noms ainsi que l’encodage UTF-8 de `name` et `title` (en signalant le fichier, l’indice dans le tableau et le champ en cas d’erreur), puis génère `project/data.js`.
- Dans le déroulement de carte par défaut, affectez le `name` de la difficulté choisie à la variable de jeu `H5MotaDifficulty` avant d’entrer sur la première carte. À défaut, le runtime utilise le premier nom configuré.
- Déclarez les difficultés et les fins correspondantes sur h5mota afin que les victoires soient comptabilisées correctement.

### Nombre d’étages (`Scripts/Source/Configs/RegionDict.lua`)

Lors de l’empaquetage, l’outil analyse statiquement la table littérale à deux niveaux de `Scripts/Source/Configs/RegionDict.lua` (sans exécuter le Lua du projet) pour générer `project/floors.min.js`. Les chemins d’étage en double ne comptent qu’une fois et chaque monde composite compte pour un seul étage (ce qui donne quatre étages dans le modèle Tour magique).

## Clôture de victoire de Tour magique

Le modèle **Tour magique** fournit une séquence complète de clôture de victoire prête à l’emploi.

Sur `Map_03`, toucher l’Actor situé en (9, 9) demande si vous souhaitez terminer la partie. Choisir **Non** ou annuler permet de continuer à jouer ; choisir **Oui** exécute [`GlobalFunctions.Scene.GameClear`](<../Scripts Lua et Blueprint/Fonctions de nœud/Scene.md#scene>), puis le Blueprint de l’Actor appelle `BackToTitle`. Cette question s’affiche même lorsque l’intégration WebGL h5mota est désactivée, auquel cas **Oui** ramène directement à l’écran de titre. Ni la défaite ni le classement intégré de Ludork Server ne déclenchent cette séquence.

Lorsque l’intégration est activée, la clôture se déroule en quatre étapes :

1. **Choisir un classement :** le joueur sélectionne un classement issu de `H5MotaBoards.lua` (paginé automatiquement au-delà de trois classements) ou ignore l’envoi.
2. **Saisir une signature :** la fenêtre dédiée `WindowH5MotaName` s’ouvre avec un champ vide pour un nom d’affichage ou un identifiant h5mota. Laisser le champ vide envoie un score anonyme sans modifier le nom du personnage en jeu ; lorsque le joueur est connecté sur h5mota et que la signature contient son identifiant numérique, la plateforme associe le score à son compte.
   - **Clavier et annulation :** appuyez sur **Tab** pour parcourir le champ de saisie, **Annuler** et **Continuer** (**Maj+Tab** inverse l’ordre), sur la flèche haut pour revenir au champ, et sur les flèches gauche/droite pour sélectionner **Annuler** ou **Continuer**. Le bouton de retour, le clic droit et **Échap** annulent la signature.
3. **Confirmer et envoyer :** sélectionner **Continuer** affiche le récapitulatif du score pour confirmation finale. Pendant l’envoi, le message de progression reste affiché et ne peut pas être fermé manuellement.
4. **Résultat et délai d’expiration :** renoncer à l’envoi, annuler la signature ou fermer le message de résultat reprend l’exécution du Blueprint. Si la requête expire après 15 secondes, le jeu signale un résultat incertain et ne réessaie pas automatiquement.

Si un autre dialogue prend le relais, si le joueur meurt ou si la scène se ferme pendant la clôture, le jeu annule la séquence sans exécuter la branche `Finished`, et l’Actor ne ramène donc pas le joueur au titre. Toute réponse réseau tardive est ignorée et ne remplace pas le nouveau dialogue, même si la plateforme a déjà reçu le score.

### Configurer les classements et les traductions

Chaque clé de `Scripts/Source/Configs/H5MotaBoards.lua` est transmise telle quelle dans `ending`, et sa fonction s’exécute une fois au début de la clôture pour renvoyer l’entier soumis dans `hp`. Le modèle ne fournit que la première entrée ci-dessous ; la seconde illustre l’ajout d’un classement personnalisé :

```lua
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
    ["Or"] = function (scene)
        return scene:getPlayer().attributes.GOLD
    end
}
return boards
```

Ajoutez les traductions d’affichage de ces clés dans la feuille **H5MotaEndings** de `Data/Locale/Locale.xlsx`, puis lancez **Exporter** :

- Les clés non traduites s’affichent telles quelles et le menu trie les entrées par clé.
- Par exemple, l’entrée par défaut affiche **HP** en anglais et **生命榜** en chinois tout en envoyant `H5MOTA_HP` dans les deux langues — utilisez `["生命榜"]` comme clé si vous souhaitez envoyer `生命榜` tel quel.
- Les accolades dans les clés et leurs traductions sont affichées littéralement sans interpolation.

## API runtime Lua et séquences personnalisées

Tous les modèles exposent `local api = require("Global.H5Mota")`, actif uniquement dans les compilations WebGL empaquetées avec h5mota activé. Les scènes de carte par défaut signalent automatiquement une nouvelle partie à la première entrée et reprennent le chronométrage au chargement d’une sauvegarde, sans signaler de nouveau départ lors des changements de carte ou des chargements. N’appelez directement les fonctions de chronométrage que si vous remplacez cet enchaînement.

| Appel | Comportement |
|---|---|
| `api.IsEnabled()` | Indique si cette compilation intègre h5mota. |
| `api.BeginGame(newGame, difficulty?, elapsedMs?)` | Lance le chronomètre à partir de `elapsedMs` (une durée absente, négative ou non finie vaut `0`, y compris au chargement). Seul `newGame = true` signale une nouvelle partie ; `difficulty` prend par défaut le premier nom configuré ou une chaîne vide. |
| `api.GetPlayTime()` | Renvoie le temps passé au premier plan pendant la partie en cours, en millisecondes, ou `0` si l’intégration est désactivée. |
| `api.EndGame()` | Arrête le chronomètre et synchronise la durée cumulée tout en conservant le temps écoulé de la partie pour l’envoi du score. |
| `api.SubmitScore(fields)` | Envoie un score de victoire approuvé par le joueur ; attendre l’`Engine.AsyncOperation` renvoyée produit `"success"` (succès), `"failed"` (échec), `"unknown"` (résultat incertain) ou `"disabled"` (intégration désactivée). Une seule requête peut être en cours à la fois et aucun nouvel essai automatique n’est effectué. |

### Champs du formulaire de score

Passez une table contenant les champs suivants à `api.SubmitScore(fields)` :

| Champ | Type | Exigence et valeur par défaut |
|---|---|---|
| `username` | `string` | Obligatoire. Passez `""` pour un envoi anonyme. |
| `ending` | `string` | Obligatoire. Transmis tel quel comme identifiant de fin/classement. |
| `hp` | `integer` | Obligatoire. Valeur principale du score. |
| `lv`, `atk`, `def`, `mdef`, `money`, `experience`, `steps`, `seed` | `integer` | Facultatifs ; chacun vaut `0` par défaut. |
| `route` | `string` | Facultatif ; omettez-le ou passez `""` pour un score sans validation par replay. |

Lorsque l’intégration est active, toute valeur absente ou non textuelle de `username`, `ending` ou `route` (ou tout champ numérique non entier) lève une erreur avant l’envoi.

### Suivi et persistance du temps de jeu

- **Temps écoulé par partie :** le jeu transmet les secondes entières écoulées de la partie dans `totalTime` et conserve les millisecondes dans les sauvegardes sous la variable de jeu `H5MotaPlayMs`.
- **Cumul entre les parties :** le navigateur cumule les millisecondes au premier plan dans `localStorage` sous la clé `<APP_NAME>_totalTime`. La perte de focus de la fenêtre ou le masquage de la page met le chronomètre en pause et enregistre le temps en attente.
- **Synchronisation avec le compte :** le temps cumulé est synchronisé périodiquement (toutes les 60 secondes) et lors des pauses uniquement lorsque le jeu est hébergé sur l’origine `https://h5mota.com` avec un compte connecté.

### Personnaliser Source.GameClear

Le nœud Blueprint [`GlobalFunctions.Scene.GameClear`](<../Scripts Lua et Blueprint/Fonctions de nœud/Scene.md#scene>) délègue à `Source.GameClear.Run()` :

- **Vide** et **Tir en barrage** terminent immédiatement.
- **Tour magique** exécute la séquence de sélection de classement et d’envoi décrite ci-dessus.

Vous pouvez remplacer `Scripts/Source/GameClear.lua` dans votre projet par votre propre interface de clôture ou collecte de score, tant que `Run()` renvoie une `Engine.AsyncOperation` qui se termine avec `true`.
