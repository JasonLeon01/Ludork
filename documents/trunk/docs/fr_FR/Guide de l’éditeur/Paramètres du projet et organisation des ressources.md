# Paramètres du projet et organisation des ressources

Un projet Ludork enregistre les paramètres de l’éditeur et de l’empaquetage dans `Main.proj`, les préférences du runtime dans sa [configuration du jeu](#configuration-du-jeu), les ressources brutes dans `Assets`, le JSON produit par l’éditeur dans `Data` et le code Lua du runtime dans `Scripts`. Les projets C++ Source incluent aussi les sources natives décrites dans [Compilation et organisation des modules](<../Développement C++ natif/Compilation et organisation des modules.md>).

Tous les JSON de projet écrits par l’éditeur (`Main.proj`, documents `Data` et enregistrements d’export) utilisent l’UTF-8 sans marque d’ordre des octets (BOM) et des fins de ligne LF sur toutes les plateformes, ce qui évite les diffs de fins de ligne propres à chaque plateforme.

## Main.proj

`Main.proj` définit la compatibilité du projet, les indicateurs de compilation native, les valeurs par défaut d’empaquetage et l’état de l’espace de travail propre au projet. Par exemple, le projet Game active C++ et FFmpeg et utilise par défaut une fenêtre d’exécution indépendante :

```json
{
  "version": "v1.0",
  "Cpp": true,
  "ffmpeg": true,
  "IncludeServer": true,
  "RunLocalServer": true,
  "IndividualWindow": true,
  "packaging": {
    "version": "1.0.0",
    "dev": false
  },
  "editor": {
    "fileExplorer": {
      "tabs": [
        {
          "number": 1,
          "path": "Assets",
          "iconView": true,
          "zoom": 100,
          "sourcesExpanded": false
        }
      ],
      "activeTabNumber": 1
    }
  }
}
```

| Clé | Rôle et règles |
|---|---|
| `version` | Version de compatibilité du moteur requise (`v<major>.<minor>`, par ex. `"v1.0"` pour l’éditeur `1.0.7`). Cette édition prend en charge `v1.0` ; une valeur absente, mal formée ou non prise en charge bloque l’ouverture. Ouvrir un projet plus ancien pris en charge ne migre pas le contenu et ne réécrit pas `version`. |
| `Cpp`, `ffmpeg` | Activent le mode C++ Source et la prise en charge de FFmpeg ; correspondent au modèle choisi à la création du projet. |
| `projectId` | UUID unique non nul au format `8-4-4-4-12` généré par **Nouveau projet** et utilisé par le [Moniteur de performances](<Page d’accueil, espace de travail et raccourcis.md#connecter-le-moniteur-à-un-jeu-mobile>) pour associer les compilations sur appareil à ce projet. |
| `IndividualWindow`, `LiveDebug` | Le [débogage en direct](<Exécution, débogage et empaquetage.md#débogage-en-direct>) est désactivé par défaut (`false`) et exige une fenêtre indépendante. Passer en mode intégré sous Windows désactive `LiveDebug`. Les points d’arrêt et les espions sont enregistrés séparément dans les [paramètres du débogueur](<Exécution, débogage et empaquetage.md#paramètres-du-débogueur>). |
| `IncludeServer`, `RunLocalServer` | Identifient respectivement un projet C++ Source doté de son propre dossier `Server/` et l’activation du [serveur local au lancement](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) (effectif uniquement lorsque `IncludeServer` vaut `true`). Cocher **Inclure le serveur** à la création définit les deux à `true` ; tout champ absent vaut `false`, et la conversion Standalone remet les deux à `false`. |
| `compiler` | Sélecteur facultatif du compilateur C++ Source sous Windows. Absent, MSVC est utilisé ; MinGW enregistre le chemin absolu de `g++.exe` (par ex. `"C:\\Tools\\mingw64\\bin\\g++.exe"`) ; LLVM Clang enregistre le chemin absolu de `clang-cl.exe` (par ex. `"C:\\Program Files\\LLVM\\bin\\clang-cl.exe"`). Sélectionner MSVC supprime ce champ. |
| `packaging.version`, `packaging.dev` | Enregistrent la version de publication de base du jeu (par défaut `"1.0.0"`) et l’indicateur interne de paquet dev (par défaut `false`), indépendamment de la `version` racine. Gérés via les options d’empaquetage ou remplacés à chaque exécution CLI ; voir [Version de publication et paquets internes](<Exécution, débogage et empaquetage.md#version-de-publication-et-paquets-internes>). |
| `editor.fileExplorer` | Enregistre `tabs` (entrées ordonnées avec `number`, `path` relatif, `iconView`, `zoom` `50–200` et `sourcesExpanded`) et `activeTabNumber`. L’onglet 1 existe toujours et ne peut pas être fermé. Par défaut `Assets`, avec les [préférences d’affichage initiales globales](<Page d’accueil, espace de travail et raccourcis.md#préférences-globales-de-léditeur>). |
| `lastOpenedMapKey` | Enregistre la dernière clé de carte sélectionnée (y compris les cartes du monde et les cartes enfants) et l’écrit immédiatement lors d’un changement de sélection, sans enregistrer les données de carte. Une valeur absente ou invalide sélectionne la première entrée (aucune si la liste est vide). Les changements de carte pendant le Débogage en direct ne la remplacent pas. |
| `editor.mapList.expanded` | Répertorie les clés des lignes parentes dépliées de la Liste des cartes (par ex. `["World_01", "Map_02"]`). Déplier ou replier des lignes ne marque pas le projet comme modifié ; l’état est enregistré avec le projet et restauré à l’ouverture. Les clés inexistantes sont ignorées et une liste vide omet l’entrée. |

Conservez les clés inconnues comme état appartenant à l’éditeur. L’apparence de l’éditeur et la disposition des fenêtres sont enregistrées globalement plutôt que dans `Main.proj` (voir [Préférences globales de l’éditeur](<Page d’accueil, espace de travail et raccourcis.md#préférences-globales-de-léditeur>)).

- **Génération et partage de l’identifiant de projet :** si `projectId` est absent, l’éditeur ou l’outil en ligne de commande l’écrit dans le projet source lors du premier empaquetage ou export Xcode iOS avec [suivi des performances activé](<Exécution, débogage et empaquetage.md#empaquetage>) ; la recherche d’appareils, `--check` et les empaquetages ordinaires ne le créent pas, et un identifiant invalide bloque tout empaquetage avec suivi jusqu’à correction. Conservez le même identifiant lorsque vous déplacez ou clonez le projet d’une machine à l’autre — s’il manque encore, générez-le sur une seule machine et partagez le `Main.proj` mis à jour avant de compiler ailleurs. Cet identifiant n’accorde aucun droit sur l’appareil.
- **Copies et conversion Standalone :** la conversion en projet Standalone conserve un `projectId` existant, mais le suivi sur mobile requiert toujours le projet C++ Source d’origine (la copie Standalone ne suit que le jeu local). Pour créer un jeu distinct à partir d’une copie, fermez la copie dans l’éditeur et supprimez uniquement sa clé `projectId` avant sa première compilation avec suivi ; modifier `projectId` laisse intacte [l’identité d’installation de l’application](<Exécution, débogage et empaquetage.md#prérequis-identité-et-hooks>).
- **Écritures concurrentes dans `Main.proj` :** lorsqu’un autre processus écrit dans `Main.proj`, l’éditeur conserve vos derniers réglages en mémoire et attend jusqu’à 10 secondes le verrou de configuration. En cas d’échec, choisissez **Enregistrer** pour réessayer une fois l’autre opération terminée ; fermer le projet avec des réglages non enregistrés propose de réessayer, d’abandonner les modifications ou d’annuler la fermeture.

- **Compilateur Windows propre à la machine :** la compilation, l’aperçu et l’empaquetage Windows exigent exactement le `compiler` configuré et signalent une erreur au lieu de basculer vers une autre chaîne d’outils. Après avoir déplacé un projet vers une autre machine, sélectionnez un compilateur local via [Changer le compilateur du projet](<Exécution, débogage et empaquetage.md#compilateur-du-projet-windows>) afin que le nettoyage de compilation requis s’exécute ; ne modifiez pas `compiler` à la main tant que d’anciennes sorties natives existent. Les modèles généraux et les projets Standalone convertis omettent ce champ.
- **Récupération des chemins de l’Explorateur de fichiers :** les chemins enregistrés doivent rester sous `Assets` ou `Data`. Si un dossier enregistré n’existe plus, la réouverture revient au parent existant le plus proche dans la même racine ; les chemins invalides, absolus, symboliques ou hors racine reviennent à `Assets`. Le texte de recherche, l’historique de navigation, la sélection et la position de défilement ne sont pas écrits dans `Main.proj`. Voir [Explorateur de fichiers et arborescence de références](<Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>).

## Configuration du jeu

Ouvrez **Jeu → Configuration du jeu** (`F3`) pour modifier la langue, l’affichage et les paramètres audio du jeu. **Confirmer** écrit immédiatement, en dehors de l’annulation du document et des modifications non enregistrées ; **Annuler** conserve les valeurs précédentes. Une erreur d’écriture laisse la boîte de dialogue ouverte.

- **Format :** macOS enregistre les paramètres dans `Main.plist` (XML) ; les autres plateformes (y compris iOS) utilisent `Main.ini`, avec des sections, des clés et des valeurs par défaut identiques. macOS ne lit ni ne migre jamais un `Main.ini` existant ; si `Main.plist` est absent, les valeurs par défaut s’appliquent et `Main.ini` reste intact. Un plist illisible ou mal formé est signalé et ne peut pas être écrasé par les valeurs par défaut — réparez-le avant d’enregistrer. Voir [Plateforme, configuration et fichiers](<../Premiers pas/Ludork Lua avancé.md#plateforme-configuration-et-fichiers>).
- **Langues :** la liste est remplie à chaque ouverture de la boîte de dialogue à partir des fichiers exportés `Scripts/Source/Locale/*.lua` (hors `Core.lua`) ; la langue actuellement configurée reste sélectionnable même si son export est absent. Exportez les modifications du classeur avant de choisir une langue nouvellement ajoutée.
- **Ligne Échelle :** toujours affichée dans l’éditeur ; la fenêtre Config du jeu ne l’affiche que si `Display.isDisplayScaleConfigurable()` indique que l’hôte la prend en charge.

### Emplacements des données utilisateur

| Plateforme | Racine des données utilisateur (`Main.plist`/`Main.ini`, `Save/`, caches du runtime) |
|---|---|
| Windows, macOS, Linux | `~/<APP_NAME>` (`C:\Users\<user>\<APP_NAME>` sous Windows, `/Users/<user>/<APP_NAME>` sous macOS), aussi bien pour Lancer, les exécutions depuis l’IDE, les exécutions directes que pour les versions empaquetées. |
| iOS | `~/Library/Application Support/<APP_NAME>` |
| Android, HarmonyOS | `<APP_NAME>` sous la racine de données utilisateur privée de l’application |
| WebGL | `/UserData/<APP_NAME>` virtuel, persisté dans IndexedDB par profil de navigateur et par origine du site (schéma, hôte et port). |

Sous Windows, le jeu refuse les liens symboliques et les points de réanalyse qui redirigent le chemin (comme les jonctions), tout en autorisant les fichiers cloud accessibles sans redirection. Lorsqu’un refus d’accès temporaire ou un conflit de partage bloque le remplacement atomique d’une configuration ou d’une sauvegarde, le jeu réessaie pendant 10 secondes au maximum, et la suppression du fichier temporaire après échec dispose de sa propre fenêtre de 10 secondes.

Sur WebGL, l’hôte restaure `/UserData/<APP_NAME>` avant l’exécution de `Entry`. Les écritures intégrées de configuration et de sauvegarde attendent IndexedDB : un remplacement atomique sur un chemin de fichier direct valide le fichier et ses répertoires parents en une seule transaction, si bien qu’un rechargement de la page conserve les écritures terminées. La publication d’un répertoire de cache modifié et la sortie normale du moteur synchronisent tous les ajouts, modifications et suppressions en attente dans les répertoires de données utilisateur montés, y compris les modifications directes du système de fichiers non validées par des sauvegardes individuelles. Effacer les données du site, changer d’origine ou utiliser la navigation privée peut supprimer ou isoler le stockage ; chaque origine possède son propre IndexedDB, et `APP_NAME` ne donne jamais d’accès entre origines.

`APP_NAME` est configuré lors de la [création du projet](<../Premiers pas/Modèles de projet.md#référence-des-modèles>) et stocké statiquement dans `Scripts/Entry.lua`. Les projets qui partagent un `APP_NAME` partagent configuration, sauvegardes et caches pour l’utilisateur actuel ; le changer pointe vers un nouveau répertoire sans migrer les anciens fichiers.

Les configurations locales au projet et `Save/` ne sont jamais lus ni écrits. Utilisez les [API de chemins du runtime](<../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#configuration>) pour résoudre les chemins, et consultez la [Référence des paramètres de jeu](<../Scripts Lua et Blueprint/Gameplay par défaut/Référence des paramètres de jeu.md>) pour les clés, les valeurs par défaut et le moment où ils s’appliquent.

## Configuration système

Ouvrez **Base de données → Configuration système** (`F4`) pour modifier les fichiers de configuration JSON sous `Data/Configs` (objets avec `type: "system"` ou sans `type`, identifiés par des chemins relatifs sans extension). Sélectionnez **Audio**, **System** ou **Gameplay** à gauche pour afficher ses champs à droite.

![Configuration système avec une liste de configurations à gauche et le formulaire sélectionné à droite](../../../images/editor/system-config.webp)

*Sélectionnez **System** pour configurer le titre, les dimensions et les paramètres de démarrage, ou **Audio** pour les ressources musicales et sonores.*

Dans **System**, vérifiez l’icône, le curseur, le fond du titre, l’habillage des fenêtres et le Blueprint du joueur initial à côté de leur nom de fichier. Dans **Audio**, le bouton de lecture permet d’écouter un son avant l’enregistrement. Les tableaux de fichiers affichent un aperçu par entrée compatible.

**Gameplay** modifie les paramètres de gameplay partagés, avec une case à cocher **Utiliser la valeur par défaut** sur chaque ligne :

- **Cochée (par défaut pour les nouvelles données) :** masque l’éditeur de valeur et écrit `null` dans `value`, si bien que le jeu utilise la valeur par défaut du script Lua. Recocher **Utiliser la valeur par défaut** efface une surcharge enregistrée.
- **Décochée :** lit le source Lua enregistré (enregistrez d’abord les modifications du script) pour remplir la valeur par défaut actuelle du script et créer une surcharge. Les surcharges existantes ne suivent pas les modifications ultérieures du script ; cochez puis décochez **Utiliser la valeur par défaut** pour relire. Si la valeur par défaut ne peut pas être lue, la ligne reste sur **Utiliser la valeur par défaut** et affiche la raison.
- **Champs de saisie :** les énumérations utilisent des listes déroulantes, le texte et les nombres acceptent la saisie, et les booléens utilisent des cases à cocher. Vider un champ numérique rétablit **Utiliser la valeur par défaut**, tandis qu’une chaîne vide, `false` et le nombre `0` sont des valeurs explicites (saisissez des valeurs positives pour le nombre d’emplacements de sauvegarde et la durée de rétrécissement du tutoriel).

Consultez la [référence de configuration Gameplay partagée](<../Modèles de jeu/Tour magique/Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>) pour les clés prises en charge et les valeurs par défaut de Tour magique. Enregistrez puis redémarrez le jeu pour appliquer les modifications. Changer d’entrée conserve les modifications non enregistrées (marquées d’un `*` dans la liste et le titre). L’enregistrement global (`Ctrl/Command+S`) écrit les modifications ; Annuler/Rétablir s’applique à la configuration sélectionnée.

## Répertoires de ressources fixes

L’éditeur protège les répertoires de projet suivants — y compris tous les fichiers et sous-répertoires qu’ils contiennent — pour la configuration du runtime et les ressources intégrées :

| Répertoire | Contenu |
|---|---|
| `Data/Configs` | Configuration du jeu (paramètres de démarrage, audio et gameplay) |
| `Data/Curves/Global` | Courbes d’animation et d’effet partagées |
| `Data/TextConfigs/Global` | Styles de texte partagés |

Vous pouvez modifier, enregistrer et copier des ressources dans ces répertoires, mais l’Explorateur de fichiers bloque le renommage (y compris les changements de casse seuls), le déplacement ou la suppression de toute entrée protégée ou de tout ancêtre qui en contient une. Sélectionner une entrée protégée avec d’autres éléments bloque l’opération entière et signale le chemin protégé.

## Assets

Les fichiers de création résident dans le répertoire physique `Assets`. Les références enregistrées doivent utiliser des chemins `/Game/Assets/...` à la casse exacte, avec des séparateurs `/` et les extensions de fichier, sur toutes les plateformes (les chemins de type `Assets/...`, les chemins relatifs à une catégorie, les chemins absolus natifs et les segments de remontée sont invalides).

`PathVars` marque un champ comme référence `/Game/Assets/...` validée, sauf si `PathRoot` sélectionne des fichiers `"Project"` ou des documents `"Data"` ; `base` dans la configuration ne définit que la racine du sélecteur. Les constructeurs de fichiers LuaSF directs et les appels standard au système de fichiers physique utilisent des chemins natifs.

Lors de la sélection des ressources, l’éditeur refuse les liens symboliques, les liens rompus, les points de réanalyse et les chemins inaccessibles entre la cible et sa racine de ressources ; la conversion de chemins et les racines de sélecteur peuvent désigner des fichiers ou répertoires pas encore créés, à condition que les ancêtres existants passent ces vérifications. À l’exécution, le jeu refuse les liens symboliques et les points de réanalyse Windows qui redirigent le chemin, tandis que les autres points de réanalyse restent soumis aux contrôles habituels des fichiers et répertoires.

Conservez les sous-répertoires de premier niveau conventionnels pour que les sélecteurs filtrent correctement : `Tilesets`, `Autotiles`, `Characters`, `Animations`, `Particles`, `Icons`, `Fonts`, `Musics`, `Sounds`, `Voices`, `Shaders`, `Panoramas`, `Transitions`, `System` et `Videos`. L’empaquetage avec `.ldpak` archive l’arborescence `Assets` entière dans `Assets.ldpak` (y compris les fichiers directement dans `Assets`) sans changer les chemins logiques.

Placez les shaders du projet et les exemples modifiables comme `GrayScale.frag` et `Vague.frag` dans `Assets/Shaders`. Le moteur charge ses shaders intégrés depuis le binaire. Un fichier du projet portant le même nom ne peut pas les remplacer.

Renommez ou déplacez les fichiers et dossiers dans `Assets` via l’éditeur pour que les références reconnues se mettent à jour automatiquement ; les renommages externes, les chaînes écrites à la main dans le source et les chemins dynamiques exigent des mises à jour manuelles. Voir [Modification et enregistrement](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

## Data et Scripts

`Data` contient le JSON produit par l’éditeur et le classeur de localisation :

| Emplacement | Format de référence et rôle |
|---|---|
| `Data/Materials` | Chemins complets `Data/Materials/...json` ; voir [Matériaux](<Matériaux.md>). |
| `Data/Subtitles` | Chemins complets `Data/Subtitles/...json` ; voir [Sous-titres de vidéo](<Sous-titres de vidéo.md>). |
| `Data/Particles` | Clés relatives sans extension comme `Combat/Hit` ; voir [Particules communes](<Particules communes.md>). |
| `Data/UI` | Clés de ressources relatives sans extension ; voir [Éditeur de ressources UI](<Éditeur de ressources UI.md>). |
| `Data/TextConfigs` | Styles de texte partagés et balises de texte enrichi (les styles de texte UI ordinaires résident sur leurs nœuds UI). |
| `Data/Locale` | Classeurs de localisation (`Locale.xlsx`, `NodeLocale.xlsx`, `LabelLocale.xlsx`) et catalogues JSON exportés réservés à l’éditeur, gérés par l’extension officielle [Locale Tools](<../Développement et installation d’extensions/Extensions officielles/Locale Tools.md>). |

`Scripts` contient le Lua du runtime, les métadonnées et les déclarations de types. Voir [Runtime Lua et modules](<../Scripts Lua et Blueprint/Runtime Lua et modules.md>), [Processus de création de l’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) et [Données générales et configuration des textes](<Données générales et configuration des textes.md>) pour l’organisation des modules et les sorties générées.

> **Important :** ne modifiez pas à la main `Engine_meta.lua`, `GlobalCore_meta.lua`, `GlobalFunctions_meta.lua` ni les déclarations Core/LuaSF générées. Gardez `Data` et `Scripts` sous forme de répertoires non archivés pendant la création ; l’empaquetage supprime `Scripts/stub` et rejette les fichiers `.d.lua` mal placés (voir [Sorties non archivées et empaquetées](<Exécution, débogage et empaquetage.md#sorties-non-archivées-et-archivées>)).

### Résolution des ressources au runtime

Les chemins logiques `/Game/Assets/...`, `/Game/Data/...` et `/Game/Scripts/...`, les références relatives `Data/...` et les noms de modules Lua sont résolus selon un ordre de priorité strict :

1. **Répertoire de données utilisateur :** sous `Engine.getUserDataPath()` (défini par `Engine.setAppName` dans l’Entry par défaut ; le script Entry lui-même se charge depuis la racine du jeu). La racine utilisateur n’a pas besoin de contenir les trois arborescences.
2. **Racine du jeu ou archive `.ldpak` :** le répertoire non archivé du jeu empaqueté, ou l’entrée d’archive.

Par exemple, `/Game/Assets/System/icon.png` charge `<user-data>/Assets/System/icon.png` s’il existe, sinon `Assets/System/icon.png` du jeu ou l’entrée correspondante de `Assets.ldpak`. Les chemins physiques absolus de Data utilisent leur emplacement explicite.

- **La source l’emporte sur le format :** un `.ldc` utilisateur remplace un `.json` du jeu, un `.luac` utilisateur remplace un `.lua` du jeu, et les variantes de shaders chiffrées suivent la même règle. Les règles de format normales de chaque API s’appliquent à l’intérieur de chaque source ; les lectures JSON à chemin exact ne retombent jamais sur des fichiers chiffrés.
- **Erreurs et énumération :** les fichiers absents passent à la source suivante, tandis que les fichiers illisibles, endommagés ou invalides signalent immédiatement leur erreur. L’énumération des répertoires Data fusionne les deux sources, déduplique et donne la priorité aux entrées utilisateur (y compris en cas de conflit fichier/répertoire) ; les fichiers ordinaires nommés `.DS_Store` sont ignorés, tandis que les répertoires de ce nom sont conservés.
- **Mises à jour téléchargées :** les jeux peuvent écrire des mises à jour dans des chemins physiques de données utilisateur ; les nouveaux fichiers prennent effet à la prochaine lecture ou au premier `require`, tandis que les modules déjà chargés et les ressources en cache conservent leurs caches actifs (pas de remplacement à chaud ni de réexécution au démarrage). Les chemins logiques `/Game/...` sont en lecture seule ; écrivez les fichiers via des chemins physiques explicites de données utilisateur. `io.open` natif et les constructeurs LuaSF directs n’utilisent pas la résolution `/Game`. Voir [Entry et ordre des modules](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#entrée-et-ordre-des-modules>).

### Ressources de carte et de carte du monde

Une carte ordinaire est un fichier `Data/Maps/<Name>.json`. Un monde composite est un dossier `Data/Maps/<WorldFolder>/` contenant un manifeste `_world.json` et des fichiers `.json` de cartes enfants directes (l’imbrication plus profonde est interdite ; les fichiers ordinaires non JSON comme `.DS_Store` sont ignorés).

L’[ordre de la Liste des cartes](<Tilesets, AutoTiles et cartes.md#liste-des-cartes-et-mondes-composites>) de l’éditeur est enregistré dans `Data/Maps/_info.json` et `Data/Maps/<WorldFolder>/_info.json` sous la forme `{"order": ["Map_01", {"Map_02": ["Map_03"]}, "World_01"]}`, où les chaînes désignent des noms de fichiers sans extension ou des dossiers de monde, et les objets à une seule clé imbriquent visuellement les lignes. Le runtime ignore `_info.json`, l’[empaquetage](<Exécution, débogage et empaquetage.md#empaquetage>) l’exclut, et `_info` est réservé comme nom de carte ou de monde.

Le nom du dossier est l’identité de chemin du monde, tandis que `_world.json` enregistre son `worldName` d’affichage et sert d’identité du monde dans les sélecteurs et les sauvegardes (masqué dans la Liste des cartes). Chaque enfant enregistre son `mapName` modifiable (qui reste valide s’il est sorti du monde) et utilise son nom de fichier comme identité de chemin et de placement.

```json
{
  "type": "worldMap",
  "worldName": "{WORLD_01}",
  "width": 256,
  "height": 192,
  "fog": {
    "enabled": false,
    "colour": [255, 255, 255, 255],
    "density": 0.5,
    "scale": 256,
    "velocity": [15, 15],
    "turbulence": 0.5,
    "seed": 0
  },
  "panorama": "",
  "layerOrder": ["floor", "default"],
  "placements": [
    {
      "map": "Map_01.json",
      "rect": [0, 0, 64, 64]
    }
  ]
}
```

- **Coordonnées et limites :** `width`, `height` et les rectangles de placement `[x, y, width, height]` utilisent des cellules indexées à partir de zéro. Chaque rectangle doit correspondre à la taille de son enfant et tenir dans le monde, et chaque enfant ne peut être placé qu’une seule fois. Les placements qui se touchent et les trous non couverts sont valides. Les chevauchements temporaires sont autorisés pendant l’édition, mais l’enregistrement rejette les placements qui se chevauchent.
- **Propriété du manifeste :** `worldName` doit être non vide. `layerOrder` est dérivé des enfants placés (les cycles contradictoires sont rejetés). Le manifeste possède le nom d’affichage du monde, sa taille, sa composition, le brouillard global et le panorama global ; l’audio, les filtres et la lumière ambiante appartiennent à chaque carte enfant.
- **Format du brouillard :** les cartes ordinaires et les mondes utilisent le même objet `fog` procédural (aucune ressource d’image de brouillard n’est requise) ; configurez-le via [Brouillard](<Tilesets, AutoTiles et cartes.md#brouillard>).

> **Remarque :** renommer ou déplacer des cartes met à jour les paramètres de fichiers de carte reconnus et les destinations dans les nœuds de Blueprint `GotoMap` et `RecordTelepoint`. Mettez à jour manuellement les chaînes arbitraires et les chemins construits dynamiquement.
