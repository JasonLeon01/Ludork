# Serveur simple : déploiement et paramètres de l’éditeur

Ludork Server est un service Node.js facultatif. Les modules Lua du projet proposent des instantanés explicites, des RPC asynchrones, des messages à sens unique et des événements en ligne via WebSocket. Le jeu décide quand récupérer, modifier ou enregistrer l’état. Le serveur ne synchronise pas automatiquement les joueurs et ne remplace pas les sauvegardes locales. Le site de gestion donne accès aux données du projet en lecture seule.

Un projet **C++ Source** peut inclure son propre serveur modifiable pour le lancement local et la création d’une archive de déploiement, ou se connecter à un service déployé séparément ; les joueurs n’ont jamais besoin d’installer Node.js. Un projet **Standalone** issu d’une conversion conserve toute connexion serveur Release compilée dans son runtime.

## Obtenir le paquet du serveur

Dans un projet créé avec [Inclure le serveur](<../Premiers pas/Modèles de projet.md#cibles-des-modèles>), ouvrez **Fichier → Empaqueter le projet → Serveur**. Vérifiez la **Version de publication** et le **Nom du projet**. Par défaut, ce nom reprend celui du dossier du projet. Il identifie les scripts et les données du projet. Conservez-le lors des mises à jour. Sur toutes les plateformes, l’éditeur applique les [règles relatives aux noms réservés](<../Premiers pas/Modèles de projet.md#référence-des-modèles>) au **Nom du projet**.

Choisissez deux ports libres et distincts pour **Port du jeu** (par défaut `6666`) et **Port d’administration** (par défaut `3333`). Saisissez une **Clé** et un **Mot de passe d’administration** non vides. L’éditeur compile le serveur depuis le dossier `Server/` du projet avec Node.js 24 ou plus récent et npm. La première compilation nécessite l’accès aux paquets npm verrouillés.

Pour `MyGame` en version `1.0.0`, l’éditeur produit l’archive `dist/MyGame-Server-1.0.0.tar.gz`. Elle contient le backend compilé, le site de gestion, les scripts Lua du projet, les manifestes des dépendances de production verrouillées, les avis et les scripts de démarrage. Le fichier `config/project.json` contient le nom du projet, les deux ports et les empreintes des identifiants. L’éditeur n’écrit jamais d’identifiants dans `Main.proj` et ne remplace une archive existante qu’une fois l’empaquetage réussi. Utilisez la même clé de projet pour [configurer le client](#configurer-un-client-empaqueté).

Pour compiler manuellement le serveur, ouvrez le dossier `Server/` du projet ou le [dossier Game/Server/ du dépôt du moteur](https://github.com/JasonLeon01/Ludork/blob/main/Game/Server/README.md). Avec Node.js 24 ou une version ultérieure et npm, exécutez `npm ci` puis `npm run build` pour compiler le backend et assembler le site de gestion avec Vite. Copiez `dist/LudorkServer/` dans un répertoire de déploiement distinct et initialisez le projet à l’aide du script de déploiement ci-dessous.

> **Important :** Les scripts de déploiement et de démarrage refusent de s’exécuter dans un checkout de sources, et une nouvelle compilation refuse d’écraser une sortie contenant `config/`, `data/`, `projects/` ou `logs/`. Gardez toujours les instances déployées en dehors de `dist/LudorkServer`.

## Déployer et démarrer

Chaque instance héberge **un seul projet**. Sur une même machine, attribuez à chaque projet son propre répertoire de déploiement, son propre répertoire de données et deux ports libres. Par exemple, une instance peut utiliser le port `7100` pour le jeu et le port `7101` pour la gestion, et une autre les ports `7200` et `7201`. Chaque instance démarre et s’arrête indépendamment.

Installez **Node.js 24 ou plus récent et npm** sur l’hôte. Une archive produite par l’éditeur est déjà configurée. Extrayez-la dans le répertoire de déploiement du projet, ouvrez `LudorkServer/`, puis exécutez `npm ci --omit=dev` et `sh start.sh` (ou `start.bat` sous Windows).

Après une compilation manuelle, exécutez les commandes suivantes pour initialiser l’instance et la démarrer.

```sh
sh deploy.sh MyGame 'project-key' 'management-password' 7100 7101
sh start.sh
```

Dans l’invite de commandes Windows, utilisez les scripts équivalents.

```bat
deploy.bat MyGame "project-key" "management-password" 7100 7101
start.bat
```

Les cinq arguments sont, dans l’ordre, le nom du projet, la clé du projet, le mot de passe d’administration, le port du jeu et le port d’administration. Respectez les règles de votre shell pour les guillemets et les caractères d’échappement, en particulier pour `$`, `%`, `!`, `&` et les guillemets. Les arguments peuvent rester dans l’historique du shell et la liste des processus. Ne placez jamais de vrais identifiants dans des scripts versionnés.

Le script de déploiement exécute `npm ci --omit=dev` pour installer les dépendances de production verrouillées, stocke les empreintes des identifiants et crée le point d’entrée Lua du projet. Le backend et le site sont déjà compilés. La version de Wasmoon retenue inclut Lua 5.4.5 en WebAssembly. Vous n’avez besoin ni d’un compilateur natif ni d’une installation système de Lua.

Le script de démarrage lance le backend et le site de gestion ensemble. Si l’un des ports est occupé, le démarrage échoue. Si l’un des services s’arrête, l’autre s’arrête aussi. Appuyez sur `Ctrl+C` pour arrêter les deux. Le déploiement n’installe pas de service système et ne configure pas de démarrage automatique.

| Objectif | Adresse avec les ports de l’exemple |
|---|---|
| Site de gestion | `http://host:7101/` |
| URL du client de jeu | `http://host:7100` |
| Point d’accès WebSocket dérivé | `ws://host:7100/api/v1/net` |

Le port du jeu dessert directement le projet. Omettez le nom du projet dans toutes les URL. Si un proxy inverse publie plusieurs jeux en HTTPS, dirigez chaque nom d’hôte public vers le port du jeu de l’instance correspondante. Réservez une adresse distincte au site de gestion.

Arrêtez l’instance avant de relancer le déploiement. Le script exige le même nom de projet. Vous pouvez changer les ports et les identifiants en conservant les données, les scripts Lua et les paramètres d’exécution existants. Les champs `gamePort` et `managementPort` se trouvent à la racine de `config/project.json`. Redémarrez l’instance après toute modification de la configuration ou des scripts Lua.

Le site de gestion accepte les adresses IP, `localhost` et ses sous-domaines. Pour autoriser un domaine de gestion personnalisé, définissez `LUDORK_ALLOWED_HOSTS=admin.example.com` avant le démarrage. Séparez les noms d’hôte exacts par des virgules, sans schéma ni port. Configurez séparément le DNS et les règles du pare-feu.

| Champ | Contraintes |
|---|---|
| Nom du projet | Nom de répertoire valide de 1 à 64 octets UTF-8, sans caractères de contrôle, `/` ni `\`. Les noms précis `.` et `..` sont exclus. Les noms chinois sont acceptés. |
| Ports du jeu et d’administration | Deux entiers distincts compris entre `1` et `65535` inclus. |
| Clé de projet | 1–4096 caractères ASCII visibles, sans espaces. Aucune valeur par défaut n’est fournie. |
| Mot de passe de gestion | 1–4096 octets UTF-8 sans caractères de contrôle. Aucune valeur par défaut n’est fournie. |

## Entrée Lua du projet

Chaque projet démarre une machine virtuelle (VM) Lua principale dans un processus dédié. Elle gère les connexions et assure les écritures dans le stockage. Elle peut lancer des VM enfants dans des processus distincts, par exemple pour héberger des parties indépendantes. Chacune possède son propre état Lua et son propre script d’entrée.

Dans un projet modifiable, écrivez le point d’entrée principal dans `Server/lua/Main.lua` et placez les modules du projet ainsi que les scripts d’entrée des VM enfants à côté de ce fichier ou dans ses sous-répertoires. Réservez `Framework/` et `Common/` aux modules partagés et `stub/` aux déclarations. Le serveur local charge les scripts depuis cette arborescence, et la cible **Serveur** de l’éditeur copie les scripts du projet dans le répertoire privé du projet déployé.

Lors du déploiement d’un projet utilisant l’entrée par défaut `Main.lua`, le script de déploiement copie les scripts du projet depuis `lua/` dans `projects/<nom-du-projet-en-hexadécimal>/` sans écraser les fichiers existants. Le modèle **Vide** charge uniquement `Framework.Net`, tandis que **Tour magique** et **Tir en barrage** enregistrent les [modules de connexion des invités et de classement](<../Modèles de jeu/Vue d’ensemble.md#classements-en-ligne>). Seul le code Lua du serveur a accès au stockage via `context.Storage`. Le nom du répertoire est l’encodage hexadécimal en minuscules des octets UTF-8 du projet (affiché pendant le déploiement). Placez-y les modules Lua appartenant au projet : le serveur charge les modules du framework et les modules partagés `Common` depuis `lua/`, ainsi que les modules du projet depuis ce répertoire privé, et n’envoie jamais les sources du projet aux clients de jeu ni ne les sert depuis le site web de gestion.

Le champ `luaEntry` à la racine de `config/project.json` (`Main.lua` par défaut) indique un chemin `.lua` relatif au répertoire du projet, avec des séparateurs `/`. Les chemins absolus, les segments vides, `.` ou `..`, les barres obliques inverses, les deux-points, les caractères de contrôle et les chemins de plus de 512 octets UTF-8 sont rejetés. Un redéploiement préserve à la fois `luaEntry` et les scripts existants du projet. Redémarrez le serveur après avoir modifié les sources ou `luaEntry`.

Le Lua du serveur utilise du Lua 5.4 ordinaire, sans les modules client Standard, `Engine` ni `GlobalCore`. Les déclarations publiques se trouvent sous `lua/stub` avec un `.emmyrc.json` propre au serveur ; les fichiers de déclaration et les répertoires `stub` sont exclus à l’exécution. Consultez [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>) pour l’enregistrement des modules, les services du contexte et les limites d’exécution.

### Modules Lua partagés

Placez le code partagé entre le client et le serveur dans `Scripts/Common/`. Par exemple, définissez et renvoyez une table de constantes dans `Scripts/Common/Enums/NetRpc.lua`, puis chargez-la de chaque côté avec `local NetRpc = require("Common.Enums.NetRpc")`. Utilisez du Lua 5.4 standard, sans globales ni modules natifs propres au client. Chaque côté charge sa propre copie en mémoire, de sorte que modifier une table d’un côté n’affecte jamais l’autre.

Les deux modèles C++ Source incluent le lien symbolique `Server/lua/Common` vers le répertoire `../../Scripts/Common`. Si vous cochez **Inclure le serveur**, la copie ou l’extraction du modèle préserve ce lien. Le chemin relatif reste valide quand vous déplacez ou renommez le dossier du projet.

En cas d’extraction manuelle, utilisez un outil qui préserve les liens symboliques vers les répertoires. Le volume doit prendre en charge les liens symboliques et votre compte doit avoir le droit d’en créer. Sous Windows, définissez `core.symlinks=true` avant d’extraire les sources du projet avec Git. Sinon, Git enregistre la cible dans un fichier texte et la compilation du serveur échoue.

Modifiez les fichiers sous `Scripts/Common/` puis relancez le jeu pour appliquer vos changements. Comme ces scripts partagés sont empaquetés dans le client, gardez les secrets et la logique propre au serveur hors de ce répertoire.

La compilation du serveur copie les fichiers `.lua` ordinaires dans `lua/Common/`. Les instances déployées fonctionnent donc sans le lien de développement. La compilation ignore les déclarations `*.d.lua` et échoue si `Scripts/Common/` contient des liens symboliques. Empaquetez et déployez le client et le serveur ensemble dès que leurs définitions partagées évoluent.

## Configurer les limites du serveur

Modifiez l’objet `runtime` à la racine de `config/project.json`. Les champs omis prennent les valeurs par défaut ci-dessous. Le redéploiement conserve ces paramètres. Redémarrez le serveur pour appliquer les modifications.

| Champ | Valeur par défaut | Portée |
|---|---:|---|
| `maxRequests` | 4096 | Appels en attente et en cours dans l’ensemble du projet |
| `maxRequestBytes` | 33554432 | Taille cumulée de ces appels en octets (32 Mio) |
| `maxInFlight` | 64 | Appels simultanés par VM, y compris ceux en attente d’une réponse de l’hôte |
| `mainMemoryMiB` | 128 | Mémoire allouée par Lua dans la VM principale, en Mio |
| `childMemoryMiB` | 64 | Mémoire allouée par Lua dans chaque VM enfant, en Mio |
| `cacheMiB` | 64 | Cache des valeurs de champs fréquemment consultées, en Mio par projet, jusqu’à 262144 champs |
| `maxChildren` | 4 | Nombre de VM enfants par projet. La valeur `0` interdit leur création |
| `maxEvents` | 1024 | Événements, abonnements et désabonnements aux canaux mis en file par un gestionnaire |
| `maxEventBytes` | 8388608 | Taille cumulée en octets des trames encodées et des noms ou identifiants des destinataires de ce gestionnaire (8 Mio) |

Les valeurs doivent être des entiers compris entre `1` et `2147483647`. Les trois limites en Mio acceptent au maximum `2048`. Seul `maxChildren` accepte zéro. Tout champ inconnu ou toute valeur incorrecte dans `runtime` empêche le démarrage. Les limites de l’allocateur Lua s’appliquent par VM. Prévoyez aussi de la mémoire pour le cache, l’index des champs, Node.js, WebAssembly et les tampons réseau. Les rappels de démarrage, de déconnexion et de perte d’une VM se partagent une réserve de 1024 appels et de 1 Mio au-delà des limites ordinaires du projet.

En local, le serveur lit ces mêmes champs dans l’objet JSON de la variable `LUDORK_LOCAL_RUNTIME`. Définissez-la dans l’environnement de l’éditeur avant de le lancer, ou démarrez une session locale depuis `Server/` en indiquant le nom du dossier du projet. Cet exemple pour un shell POSIX désactive les VM enfants.

```sh
LUDORK_LOCAL_RUNTIME='{"maxChildren":0}' node tools/project.mjs local MyGame
```

Attendez le message `LUDORK_SERVER_READY` avant de vous connecter. Gardez l’entrée standard ouverte pendant la session et fermez-la pour arrêter les deux services. Ces réglages locaux s’appliquent uniquement au processus lancé et restent exclus de l’archive de déploiement.

## Proxys de confiance et clés HMAC

Si les joueurs se connectent via un proxy inverse, renseignez `trustedProxies` à la racine de `config/project.json`. Voici le fragment à utiliser si le seul proxy passe par l’adresse de bouclage IPv4 pour joindre le backend.

```json
{"trustedProxies":["127.0.0.1"]}
```

Indiquez au plus 256 adresses IPv4 ou IPv6 ou blocs CIDR. Ne déclarez que les proxys que vous contrôlez. Configurez le premier proxy exposé aux joueurs pour qu’il remplace tout en-tête `X-Forwarded-For` fourni par le client. Le serveur examine d’abord le pair TCP. Si ce pair est de confiance, le serveur parcourt la chaîne de droite à gauche en sautant les proxys de confiance. Il retient la première adresse non approuvée ou, à défaut, celle située à gauche. Il rejette les chaînes de plus de 32 adresses et les adresses incorrectes rencontrées pendant cet examen. La liste est vide par défaut. Le serveur ignore l’adresse transmise en mode local ou si le pair n’est pas de confiance. Le redéploiement conserve la liste. Redémarrez après modification.

`context.PeerAddress` identifie toujours le pair TCP. Les limites de fréquence des connexions et des opérations sur les mots de passe s’appliquent à `context.ClientAddress`. Sans chaîne de confiance, les joueurs utilisant un même proxy partagent ces quotas.

Pour utiliser `context.Crypto:HmacSha256(name, message)`, fournissez le secret avant le démarrage du backend dans la variable d’environnement `LUDORK_SERVER_HMAC_<PROJECT_HEX>_<NAME>`. Encodez les octets UTF-8 du nom du projet en hexadécimal **majuscule**. Le nom de clé commence par une lettre ASCII majuscule et contient au plus 64 lettres ASCII majuscules, chiffres ou traits de soulignement. Pour la clé `LOGIN` du projet `MyGame`, utilisez `LUDORK_SERVER_HMAC_4D7947616D65_LOGIN`. Sa valeur doit représenter 32 à 64 octets aléatoires sous forme de 64 à 128 chiffres hexadécimaux. Gardez les secrets hors des scripts, des paquets clients, des fichiers de projet et des journaux.

## Configurer le client de développement

Dans un projet doté d’un serveur, cliquez sur la flèche à côté de **Compiler** pour cocher ou décocher **Exécuter le serveur local** ; l’éditeur enregistre immédiatement ce choix dans [Main.proj](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>). Modifier cette option met à jour la connexion Debug et exige une recompilation via **Compiler** ou **Compiler et lancer**. Lorsque l’option est désactivée, l’intégration serveur est désactivée en Debug et **Lancer** démarre uniquement le client.

Une fois les vérifications de compilation et d’exportation réussies, **Lancer** prépare le serveur dans `Server/` : il installe les dépendances npm verrouillées lors de la première utilisation ou si nécessaire, recompile les sources modifiées et attend que l’entrée Lua du projet, le backend et le site web de gestion soient prêts avant de lancer le jeu. Si le démarrage échoue (par exemple parce que le port `6666` ou `3333` est déjà occupé), le jeu ne démarre pas. **Arrêter**, l’annulation et la fermeture du jeu arrêtent le serveur démarré pour cette session ; relancez le jeu pour charger les scripts modifiés. **Compiler** et **Exporter** seuls ne démarrent jamais le serveur.

Le lancement local utilise toujours l’adresse de bouclage et ses ports fixes, indépendamment des ports de déploiement. Le client Debug se connecte à `http://127.0.0.1:6666` avec une clé vide. Ouvrez `http://127.0.0.1:3333/` et validez les deux champs de connexion vides. Les données de test persistent dans `Server/data/` d’une exécution à l’autre. Conservez les données de production à part car les autres processus locaux peuvent accéder au service.

## Configurer un client empaqueté

Pour une cible de jeu **C++ Source** dans **Fichier → Empaqueter le projet**, cochez **Activer le serveur Ludork** et saisissez l’URL et la clé de production ; cela fonctionne avec tout service déjà déployé, même si le projet ne contient pas de dossier `Server/`. À chaque nouvelle ouverture, la fenêtre repart décochée avec les champs vides. L’archive du serveur et le paquet du client se produisent séparément.

Saisissez uniquement le schéma, le nom d’hôte ou l’adresse IP et, si nécessaire, le port. Par exemple, `https://game.example.com` sélectionne WebSocket sécurisé (WSS) et `http://host:7100` sélectionne WS en clair. Utilisez l’adresse publique du jeu même si le proxy se connecte à un port différent. Omettez le nom du projet, `/api/v1`, les identifiants, les paramètres de requête et le fragment.

Pour WebGL, indiquez un port public accepté par le navigateur, par exemple le port HTTPS 443. Les [règles de blocage des ports de Fetch](https://fetch.spec.whatwg.org/#port-blocking) empêchent la sonde de santé du navigateur de joindre directement le port `6666`. Le proxy inverse doit transmettre les requêtes et les demandes de mise à niveau WebSocket au serveur.

Terminez TLS sur le proxy inverse. Transmettez les contrôles de santé sur `/api/v1/health` et les demandes de mise à niveau WebSocket sur `/api/v1/net` au port du jeu sans ajouter de préfixe de projet. Indiquez l’URL publique finale et configurez une chaîne de certificats valide pour son nom d’hôte. Les clients natifs rejettent les redirections et les certificats invalides sans revenir à une connexion en clair. Une page de jeu servie en HTTPS exige HTTPS/WSS, même pour `localhost`.

Les clients natifs exigent des fins de ligne CRLF dans les en-têtes des réponses au contrôle de santé HTTP et à la mise à niveau WebSocket, et rejettent tout nom de champ invalide, espace avant les deux-points ou ligne de continuation repliée commençant par une espace ou une tabulation.

Les requêtes de contrôle de santé du navigateur sont publiques, sans identifiants et accessibles depuis d’autres origines. Les API de gestion sont réservées au site de gestion de même origine. Les clients natifs et web s’authentifient dès le premier message décrit dans [Messages WebSocket](<Protocole HTTP.md#messages-websocket>). Déployez ensemble les versions correspondantes du client et du serveur. La connexion annonce la version `1`. Le client doit prendre en charge les trames binaires du jeu et accuser réception de la trame de contrôle `reset` avec `reset_ack` lors de la reprise d’une VM.

La [conversion en projet Standalone](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) offre la même configuration Release à activer explicitement. Le projet modifiable converti utilise cette connexion compilée, qui ne peut pas être changée sans une autre compilation **C++ Source**.

L’empaquetage direct du client utilise toujours **Release**, y compris pour les paquets internes marqués dev. Pour l’empaquetage en CLI ou en CI, fournissez `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` et `LUDORK_SERVER_KEY` dans l’environnement du processus ; omettez `LUDORK_SERVER_ENABLED` ou fixez-le à `0` pour désactiver l’intégration. Récupérez les valeurs de production depuis un magasin de secrets plutôt que d’intégrer des littéraux dans des commandes versionnées.

Par exemple, transmettez ces variables d’environnement à une étape d’empaquetage GitHub Actions sous Windows en utilisant les secrets du dépôt (n’affichez jamais les valeurs des secrets) :

```yaml
- name: Package game
  shell: cmd
  env:
    LUDORK_SERVER_ENABLED: '1'
    LUDORK_SERVER_URL: ${{ secrets.LUDORK_SERVER_URL }}
    LUDORK_SERVER_KEY: ${{ secrets.LUDORK_SERVER_KEY }}
  run: tools\pack_project.bat --release Game
```

Un build avec intégration activée définit `LUDORK_SERVER_AVAILABLE` et intègre le transport, l’URL et la clé dans le binaire. Lorsque l’intégration est désactivée, les appels serveur affichent un diagnostic et retournent immédiatement ; consultez [Intégration serveur désactivée](<API client native.md#intégration-serveur-désactivée>) pour les valeurs de retour et les opérations locales disponibles dans ce cas.

### Connexion au serveur depuis Xcode

Pour un [projet Xcode exporté](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#projets-xcode>), créez le dossier `~/Library/Application Support/Ludork/Xcode/<PRODUCT_BUNDLE_IDENTIFIER>/` sur le Mac de compilation. Remplacez `<PRODUCT_BUNDLE_IDENTIFIER>` par l’identifiant effectif de l’application dans Xcode. Pour iOS, choisissez d’abord l’équipe de signature, car elle détermine une partie de cet identifiant.

Créez `Debug.json` pour Run ou `Release.json` pour Archive dans ce dossier. Chaque fichier contient un objet JSON avec deux chaînes de caractères. Indiquez [l’adresse publique du jeu](#configurer-un-client-empaqueté) dans `url` et la clé du projet dans `key` (1 à 4 096 caractères ASCII visibles, sans espaces).

```json
{"url":"https://game.example.com","key":"example-only"}
```

Un fichier absent désactive l’intégration pour la configuration concernée. Un fichier invalide interrompt la compilation. Les fichiers restent en dehors du projet exporté et les valeurs sélectionnées sont intégrées au client à la compilation. Recompilez après toute modification. L’empaquetage direct dans Ludork conserve ses propres paramètres.

## Gestion et limites opérationnelles

Pour un service déployé, ouvrez le site web de gestion et connectez-vous avec la clé de projet et le mot de passe de gestion. Il fournit une vue d’ensemble de l’exécution du projet, la consultation paginée des comptes, catégories et champs, la recherche en lecture seule multi-comptes, l’inspection en arbre Lua typé et en Lua formaté (entiers exacts, chaînes d’octets échappées et taille et date de mise à jour des catégories), l’actualisation automatique, le changement de thème clair/sombre et la déconnexion. Consultez [Gestion en lecture seule](<Protocole HTTP.md#santé-http-et-gestion-en-lecture-seule>) pour les points d’accès de gestion, la portée des cookies et l’expiration des sessions.

La vue d’ensemble affiche la mémoire Lua, les VM enfants, le retard des ticks, les canaux et les sessions en ligne, dont celles liées à un compte. Comparez les appels en attente et en cours aux limites du projet. Les appels en attente de l’hôte, les refus d’admission, les délais dépassés et les échecs des messages à sens unique sont comptés séparément. Le panneau de stockage affiche la file des écritures, la taille du journal de préécriture (WAL), les nombres de validations, de synchronisations et de compactages, ainsi que l’utilisation du cache et les lectures satisfaites ou non par celui-ci. Une synchronisation peut rendre plusieurs transactions persistantes.

Les modèles source et les paquets clients excluent tout état privé du serveur. L’archive de déploiement produite par l’éditeur inclut le fichier initial `config/project.json` et le code Lua du projet, mais exclut les dépendances installées, les journaux d’activité et les données utilisateur. Avant de remplacer un déploiement, arrêtez le service, puis sauvegardez ensemble `config/`, `projects/` et l’intégralité de `data/`. Restreignez l’accès à ces répertoires.

Utilisez un SSD directement relié à un seul hôte et une seule instance par répertoire de données. Le manifeste `CURRENT` situé dans `data/<nom-du-projet-en-hexadécimal>/` identifie les fragments binaires d’instantanés `.ldata` et les segments `.wal` nécessaires à la reprise. Conservez-les ensemble. Le compactage publie le nouvel instantané avant de retirer les fichiers remplacés. Les écritures continuent dans un autre segment du WAL.

Au démarrage, le serveur reconstruit l’index des champs et rejoue les transactions complètes. Il isole dans un fichier `tail-*` un dernier enregistrement incomplet identifiable dans le WAL actif. Tout format inconnu, fichier de catégorie ancien ou contenu corrompu empêche le démarrage. Le serveur ne migre ni ne supprime ces fichiers. Si le stockage passe en lecture seule, conservez le répertoire entier, corrigez le problème et redémarrez. Une écriture peut déjà avoir été validée en cas d’échec de la réponse. Consultez les données enregistrées avant toute nouvelle tentative. Voir [Services de stockage](<Protocole HTTP.md#services-de-stockage>).

Le backend détient un verrou d’instance sur le répertoire de données. Un verrou obsolète laissé par un processus terminé est récupéré automatiquement ; pour un verrou incomplet ou un PID réutilisé, confirmez qu’aucune instance n’est en cours d’exécution avant de supprimer `data/.server.lock` manuellement.

> **Avertissement** — La clé de projet intégrée à un jeu distribué peut être extraite. Elle contrôle uniquement l’accès au projet. Le code Lua du projet doit vérifier les identifiants du joueur avant de lier un compte et contrôler les droits de chaque opération. Tous les modules distants exigent un compte lié, sauf ceux qui déclarent explicitement `AllowAnonymous = true`. Protégez les échanges des joueurs et du site de gestion avec TLS ou un réseau de confiance. HTTP et WS en clair exposent les identifiants et les données.

Poursuivez avec l’[API client native](<API client native.md>) et [Lua serveur et protocole](<Protocole HTTP.md>).
