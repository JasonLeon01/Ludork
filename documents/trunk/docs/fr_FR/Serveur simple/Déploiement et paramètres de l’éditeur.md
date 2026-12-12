# Serveur simple : déploiement et paramètres de l’éditeur

Ludork Server est un service Node.js facultatif doté d’une couche logique Lua qui fournit des instantanés de données explicites, des RPC sans valeur de retour et des événements en ligne via WebSocket. Les données de compte sont stockées dans des fichiers de catégorie `.ldata` contenant uniquement des données et consultées via un site web de gestion en lecture seule ; le code de gameplay décide quoi récupérer, actualiser ou écrire, et le service ne synchronise pas automatiquement l’état multijoueur et ne remplace pas les sauvegardes locales.

Un projet **C++ Source** peut inclure son propre serveur modifiable pour le lancement local et la création d’une archive de déploiement, ou se connecter à un service déployé séparément ; les joueurs n’ont jamais besoin d’installer Node.js. Un projet **Standalone** issu d’une conversion conserve toute connexion serveur Release compilée dans son runtime.

## Obtenir le paquet du serveur

Pour un projet créé avec [Inclure le serveur](<../Premiers pas/Modèles de projet.md#cibles-des-modèles>), ouvrez **Fichier → Empaqueter le projet → Serveur**. Vérifiez la **Version de publication** et le **Nom du projet** (qui reprend par défaut le nom du dossier du projet et doit être un nom de répertoire valide respectant les contraintes ci-dessous ; **Chemin d’accès** prévisualise le chemin encodé pour l’URL), puis saisissez une **Clé** et un **Mot de passe d’administration** non vides. L’éditeur utilise Node.js 24 ou plus récent et npm pour compiler le serveur depuis le dossier `Server/` du projet ; la première compilation requiert l’accès aux paquets npm verrouillés.

Pour `MyGame` en version `1.0.0`, l’archive produite est `dist/MyGame-Server-1.0.0.tar.gz`. Elle contient le backend compilé, le site web de gestion, les scripts Lua du projet, les hachages des identifiants dans `config/projects.json`, les manifestes de dépendances de production verrouillés, les avis et les scripts de démarrage. L’éditeur n’écrit jamais d’identifiants dans `Main.proj` et ne remplace une archive de même nom qu’après réussite de l’empaquetage. Utilisez le même nom de projet et la même clé pour [configurer le client](#configurer-un-client-empaqueté).

[GitHub Releases](https://github.com/JasonLeon01/Ludork/releases) distribue le **modèle source** sous le nom `LudorkServer-<version-de-l’éditeur>.tar.gz` (les archives CI temporaires utilisent le SHA du commit du dépôt à la place de la version). Pour compiler manuellement, extrayez le modèle et entrez dans `LudorkServer/` — ou travaillez directement dans le [dossier Server du dépôt](https://github.com/JasonLeon01/Ludork/blob/main/Server/README.md) — puis exécutez `npm ci` et `npm run build` avec Node.js 24 ou plus récent afin de compiler le backend et d’assembler le site web de gestion avec Vite. Copiez `dist/LudorkServer/` dans un répertoire de déploiement distinct et initialisez un projet à l’aide du script de déploiement ci-dessous.

> **Important :** Les scripts de déploiement et de démarrage refusent de s’exécuter dans un checkout de sources, et une nouvelle compilation refuse d’écraser une sortie contenant `config/`, `data/`, `projects/` ou `logs/`. Gardez toujours les instances déployées en dehors de `dist/LudorkServer`.

## Déployer et démarrer

Installez **Node.js 24 ou plus récent avec npm** sur la machine de déploiement. Une archive produite par l’éditeur étant déjà configurée, extrayez-la dans un répertoire distinct, ouvrez `LudorkServer/`, puis exécutez `npm ci --omit=dev` suivi de `sh start.sh` (ou `start.bat` sous Windows).

Après une compilation manuelle, exécutez les commandes suivantes pour initialiser un projet et démarrer le service ; le même script de déploiement permet également d’ajouter un projet ou de renouveler les identifiants sur une instance arrêtée.

```sh
sh deploy.sh MyGame 'project-key' 'management-password'
sh start.sh
```

L’invite de commandes Windows utilise les scripts équivalents :

```bat
deploy.bat MyGame "project-key" "management-password"
start.bat
```

Les trois arguments sont le nom du projet, la clé de projet et le mot de passe de gestion. Mettez-les entre guillemets et échappez-les pour votre shell, en particulier `$`, `%`, `!`, `&` et les guillemets. Les arguments de commande peuvent persister dans l’historique du shell et la liste des processus ; ne placez jamais d’identifiants réels dans des scripts versionnés.

- **Dépendances et runtime :** Le déploiement exécute `npm ci --omit=dev` pour installer les dépendances de production verrouillées, stocke les hachages des identifiants et crée une entrée Lua de projet sans compiler le backend ni reconstruire le site web. La dépendance Wasmoon épinglée embarque Lua 5.4.5 en WebAssembly : aucune installation de Lua sur le système ni compilateur natif n’est requis.
- **Ports et cycle de vie :** Node.js exécute le backend compilé sur le port `6666` et sert le site web de gestion construit sur le port `3333`. Le démarrage lance les deux services, échoue si l’un des ports est occupé et arrête le service frère si l’un des deux échoue ; appuyez sur `Ctrl+C` pour arrêter les deux. Le déploiement n’installe pas de service système et ne configure pas de démarrage automatique.

| Objectif | Adresse |
|---|---|
| Site web de gestion | `http://IP:3333/MyGame/` |
| URL du client de jeu | `http://IP:6666/MyGame` |
| Point d’accès WebSocket dérivé | `ws://IP:6666/MyGame/api/v1/net` |

Tous les projets d’une même instance de serveur partagent les ports **3333** et **6666** tout en conservant des clés, mots de passe, données, processus Lua et sessions de gestion distincts. Relancez deploy avec un autre nom de projet pour ajouter un projet, ou redéployez un nom existant pour renouveler ses identifiants tout en préservant ses données, ses sources Lua et ses paramètres de projet.

Déployez les projets séquentiellement, arrêtez l’instance pendant la réinstallation des dépendances et redémarrez-la pour charger les modifications de configuration ou de sources Lua.

Les adresses IP, `localhost` et ses sous-domaines fonctionnent directement, ainsi que tout [domaine lié au projet](#lier-un-domaine-à-un-projet). Pour accéder au site web de gestion via un autre domaine, définissez `LUDORK_ALLOWED_HOSTS=games.example.com` avant le démarrage (plusieurs noms d’hôtes autorisés se séparent par des virgules, la correspondance est exacte, et le schéma et le port sont omis). Configurez séparément le DNS et les règles de pare-feu.

| Champ | Contraintes |
|---|---|
| Nom du projet | 1–64 octets UTF-8 ; aucun caractère de contrôle, ni `/`, ni `\`, ni les noms exacts `.` et `..`. S’encode comme un seul segment de chemin d’URL ; les noms chinois sont pris en charge. |
| Clé de projet | 1–4096 caractères ASCII visibles, sans espaces. Aucune valeur par défaut n’est fournie. |
| Mot de passe de gestion | 1–4096 octets UTF-8 sans caractères de contrôle. Aucune valeur par défaut n’est fournie. |

## Entrée Lua du projet

Chaque projet démarre une machine virtuelle (VM) Lua principale dans un processus dédié. Elle gère les connexions et assure les écritures dans le stockage. Elle peut lancer des VM enfants dans des processus distincts, par exemple pour héberger des parties indépendantes. Chacune possède son propre état Lua et son propre script d’entrée.

Dans un projet modifiable, écrivez le point d’entrée principal dans `Server/lua/templates/Main.lua`. Placez les scripts d’entrée des VM enfants et les modules du projet dans la même arborescence. Le serveur local y charge les scripts et la cible **Serveur** de l’éditeur les copie dans le répertoire privé du projet déployé.

Le script de déploiement crée `projects/<nom-du-projet-en-hexadécimal>/Main.lua`, qui enregistre initialement `Modules.Storage`. Le nom du répertoire est l’encodage hexadécimal en minuscules des octets UTF-8 du projet (affiché pendant le déploiement). Placez-y les modules Lua appartenant au projet : le serveur charge les modules du framework depuis `lua/` et les modules du projet depuis ce répertoire privé, et n’envoie jamais les sources du projet aux clients de jeu ni ne les sert depuis le site web de gestion.

Chaque objet de projet dans `config/projects.json` peut définir `luaEntry` (`Main.lua` par défaut) vers un chemin `.lua` relatif à l’intérieur du répertoire de ce projet, avec des séparateurs `/`. Les chemins absolus, les segments vides, `.` ou `..`, les barres obliques inverses, les deux-points, les caractères de contrôle et les chemins de plus de 512 octets UTF-8 sont rejetés. Un redéploiement préserve à la fois `luaEntry` et le fichier d’entrée existant. Redémarrez le serveur après avoir modifié les sources ou `luaEntry`.

Le Lua du serveur utilise du Lua 5.4 ordinaire, sans les modules client Standard, `Engine` ni `GlobalCore`. Les déclarations publiques se trouvent sous `lua/stub` avec un `.emmyrc.json` propre au serveur ; les fichiers de déclaration et les répertoires `stub` sont exclus à l’exécution. Consultez [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>) pour l’enregistrement des modules, les services du contexte et les limites d’exécution.

## Configurer les limites du serveur

Dans `config/projects.json`, modifiez l’objet `runtime` dans les paramètres existants du projet, par exemple `projects["MyGame"].runtime`. Les champs omis prennent les valeurs par défaut ci-dessous. Le redéploiement conserve ces paramètres. Redémarrez le serveur pour appliquer les modifications.

| Champ | Valeur par défaut | Portée |
|---|---:|---|
| `maxRequests` | 4096 | Appels en attente et en cours dans l’ensemble du projet |
| `maxRequestBytes` | 33554432 | Taille cumulée de ces appels en octets (32 Mio) |
| `maxInFlight` | 64 | Appels simultanés par VM, y compris ceux en attente d’une réponse de l’hôte |
| `mainMemoryMiB` | 128 | Mémoire allouée par Lua dans la VM principale, en Mio |
| `childMemoryMiB` | 64 | Mémoire allouée par Lua dans chaque VM enfant, en Mio |
| `maxChildren` | 4 | Nombre de VM enfants par projet. La valeur `0` interdit leur création |
| `maxEvents` | 1024 | Événements, abonnements et désabonnements aux canaux mis en file par un gestionnaire |
| `maxEventBytes` | 8388608 | Taille cumulée en octets des trames encodées et des noms ou identifiants des destinataires de ce gestionnaire (8 Mio) |

Les valeurs doivent être des entiers compris entre `1` et `2147483647`. Les deux plafonds de mémoire acceptent au maximum `2048`. Seul `maxChildren` accepte zéro. Tout champ inconnu ou toute valeur incorrecte dans `runtime` empêche le démarrage. Les plafonds de mémoire s’appliquent aux allocations Lua dans chaque processus. Prévoyez aussi de la mémoire pour Node.js, WebAssembly et les tampons réseau. Les rappels de démarrage, de déconnexion et de perte d’une VM se partagent une réserve de 1024 appels et de 1 Mio au-delà des limites ordinaires du projet.

En local, le serveur lit ces mêmes champs dans l’objet JSON de la variable `LUDORK_LOCAL_RUNTIME`. Définissez-la dans l’environnement de l’éditeur avant de le lancer, ou démarrez une session locale depuis `Server/` en indiquant le nom du dossier du projet. Cet exemple pour un shell POSIX désactive les VM enfants.

```sh
LUDORK_LOCAL_RUNTIME='{"maxChildren":0}' node tools/project.mjs local MyGame
```

Attendez le message `LUDORK_SERVER_READY` avant de vous connecter. Gardez l’entrée standard ouverte pendant la session et fermez-la pour arrêter les deux services. Ces réglages locaux s’appliquent uniquement au processus lancé et restent exclus de l’archive de déploiement.

## Configurer l’intervalle d’écriture

Chaque projet possède un champ `ipWriteIntervalSeconds` dans `config/projects.json` (sous `projects["MyGame"]` pour le projet d’exemple). Les nouveaux déploiements le fixent à **180 secondes**, et son omission sélectionne 180. Modifiez ce champ dans l’objet de projet existant en préservant les hachages des identifiants et les autres projets :

```json
{"ipWriteIntervalSeconds":180}
```

Il s’agit d’un fragment d’objet de projet, pas d’un fichier de remplacement. Fixez `0` pour désactiver l’intervalle, ou un entier non négatif jusqu’à `9007199254740991` pour choisir une autre durée ; les valeurs fractionnaires, les chaînes, `null` et les nombres négatifs sont rejetés. Le redéploiement d’un projet préserve son intervalle et ses données. **Redémarrez le serveur après modification**, car le processus en cours d’exécution ne recharge pas automatiquement la configuration.

L’intervalle ne s’applique qu’à la RPC `Storage.WriteField` fournie et est partagé entre les écritures issues de la même adresse IP TCP client vers le même projet (les utilisateurs derrière un NAT partagé ou un proxy inverse partagent un seul quota). Les RPC personnalisées implémentent leurs propres règles métier et n’en héritent pas, et les autres projets ont des quotas indépendants.

Consultez [Limites de fréquence d’écriture](<Protocole HTTP.md#limites-de-fréquence-décriture>) pour le comportement d’admission, d’échec et de redémarrage, et [Cycle de vie des RPC](<API client native.md#appeler-des-rpc-et-recevoir-des-événements>) pour la gestion des résultats incertains.

## Lier un domaine à un projet

Un objet de projet dans `config/projects.json` peut lister des noms d’hôtes dans `hosts` afin qu’un domaine tel que `mygame.example.com` identifie le projet sans segment de chemin de projet :

```json
{"hosts":["mygame.example.com"]}
```

Il s’agit d’un fragment d’objet de projet, comme `ipWriteIntervalSeconds`. Chaque entrée doit être un nom d’hôte exact en minuscules, sans schéma ni port, et un nom d’hôte ne peut appartenir qu’à un seul projet ; des entrées invalides ou en double empêchent le serveur de démarrer. Omettre `hosts` ne lie aucun domaine. Le redéploiement préserve la liste. **Redémarrez le serveur après modification.**

Pour une requête dont l’en-tête `Host` correspond à un nom d’hôte lié, le backend sert `/api/v1/...` (y compris le point d’accès WebSocket) comme le `/<projet>/api/v1/...` de ce projet, ce qui permet aux clients de jeu d’utiliser `http://mygame.example.com:6666`. Les chemins de projet explicites fonctionnent sur tous les hôtes, tandis que les hôtes non liés n’exposent aucun projet à `/api/v1`.

Le site web de gestion accepte les noms d’hôte liés à `http://mygame.example.com:3333/MyGame/`. Pointez vous-même l’enregistrement DNS du domaine vers le serveur ; la liaison de domaine ne modifie pas les ports.

## Configurer le client de développement

Dans un projet doté d’un serveur, cliquez sur la flèche à côté de **Compiler** pour cocher ou décocher **Exécuter le serveur local** ; l’éditeur enregistre immédiatement ce choix dans [Main.proj](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>). Modifier cette option ou renommer le dossier du projet met à jour la connexion Debug et exige une recompilation via **Compiler** ou **Compiler et lancer**. Lorsque l’option est désactivée, l’intégration serveur est désactivée en Debug et **Lancer** démarre uniquement le client.

Une fois les vérifications de compilation et d’exportation réussies, **Lancer** prépare le serveur dans `Server/` : il installe les dépendances npm verrouillées lors de la première utilisation ou si nécessaire, recompile les sources modifiées et attend que l’entrée Lua du projet, le backend et le site web de gestion soient prêts avant de lancer le jeu. Si le démarrage échoue (par exemple parce que le port `6666` ou `3333` est déjà occupé), le jeu ne démarre pas. **Arrêter**, l’annulation et la fermeture du jeu arrêtent le serveur démarré pour cette session ; relancez le jeu pour charger les scripts modifiés. **Compiler** et **Exporter** seuls ne démarrent jamais le serveur.

Les services locaux écoutent uniquement sur `127.0.0.1`. Le client Debug se connecte à `http://127.0.0.1:6666/<projet>` (où `<projet>` est le nom du dossier du projet encodé pour l’URL) avec une clé vide. Pour ouvrir le site web de gestion local sur `http://127.0.0.1:3333/<projet>/`, laissez les deux champs de connexion vides et validez le formulaire. Les données de test persistent dans `Server/data/` d’une exécution à l’autre ; les autres processus locaux pouvant accéder à ce service, conservez les données de production à part.

## Configurer un client empaqueté

Pour une cible de jeu **C++ Source** dans **Fichier → Empaqueter le projet**, cochez **Activer le serveur Ludork** et saisissez l’URL et la clé de production ; cela fonctionne avec tout service déjà déployé, même si le projet ne contient pas de dossier `Server/`. À chaque nouvelle ouverture, la fenêtre repart décochée avec les champs vides. L’archive du serveur et le paquet du client se produisent séparément.

Utilisez `http://host:6666/project` (ou `http://host:6666` lorsque `host` est [lié au projet](#lier-un-domaine-à-un-projet)), sans `/api/v1`, identifiants, paramètres de requête ni fragment. Les clients natifs utilisent HTTP/WS ; la cible WebGL accepte aussi HTTPS et en déduit WSS.

Une page de jeu HTTPS exige un point d’accès serveur HTTPS/WSS ; le client rejette HTTP/WS (y compris `localhost`) avant d’envoyer une requête. Terminez TLS via un proxy inverse placé devant le serveur HTTP et transférez à la fois les routes du projet et les montées de version WebSocket.

Les requêtes de contrôle de santé du navigateur sont publiques, sans identifiants et accessibles depuis d’autres origines. Les API de gestion sont réservées au site de gestion de même origine. Les clients natifs et web s’authentifient dès le premier message décrit dans [Messages WebSocket](<Protocole HTTP.md#messages-websocket>). Déployez ensemble les versions correspondantes du client et du serveur. La connexion annonce toujours la version `1`. Lors de la reprise d’une VM, le client doit aussi traiter la trame de contrôle distincte `reset` et en accuser réception avec `reset_ack`.

La [conversion en projet Standalone](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) offre la même configuration Release à activer explicitement. Le projet modifiable converti utilise cette connexion compilée, qui ne peut pas être changée sans une autre compilation **C++ Source**.

L’empaquetage du client utilise toujours **Release**, y compris pour les paquets internes marqués dev. Pour l’empaquetage en CLI ou en CI, fournissez `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` et `LUDORK_SERVER_KEY` dans l’environnement du processus ; omettez `LUDORK_SERVER_ENABLED` ou fixez-le à `0` pour désactiver l’intégration. Récupérez les valeurs de production depuis un magasin de secrets plutôt que d’intégrer des littéraux dans des commandes versionnées.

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

## Gestion et limites opérationnelles

Pour un service déployé, ouvrez le site web de gestion et connectez-vous avec la clé de projet et le mot de passe de gestion. Il fournit une vue d’ensemble de l’exécution du projet, le filtrage par compte et par catégorie, la recherche en lecture seule multi-comptes, l’inspection en arbre Lua typé et en Lua formaté (entiers exacts, chaînes d’octets échappées et métadonnées `.ldata`), l’actualisation automatique, le changement de thème clair/sombre et la déconnexion. Consultez [Gestion en lecture seule](<Protocole HTTP.md#santé-http-et-gestion-en-lecture-seule>) pour les points d’accès de gestion, la portée des cookies et l’expiration des sessions.

La vue d’ensemble affiche la consommation de mémoire Lua de toutes les VM, le nombre de VM enfants, le retard des ticks, les canaux actifs et les sessions en ligne. Comparez le nombre et le volume des appels en file et en cours avec les limites du projet. Les appels en attente d’une réponse de l’hôte sont décomptés séparément. Les refus d’admission indiquent une saturation de la file. Un compteur distinct recense les appels ayant dépassé leur délai. Le résumé du stockage réutilise les résultats d’une analyse pendant une seconde au maximum et s’actualise après une écriture.

Les modèles source et les paquets clients excluent tout état privé du serveur. L’archive de déploiement produite par l’éditeur inclut le fichier initial `config/projects.json` et le code Lua du projet, mais exclut les dépendances installées, les journaux d’activité et les données utilisateur. Avant de remplacer un déploiement, arrêtez le service, puis sauvegardez ensemble `config/`, `projects/` et l’intégralité de `data/`, y compris les répertoires cachés `.batch-*`. Restreignez l’accès à ces répertoires.

Conservez les journaux de transactions et les fichiers de catégories de chaque projet sur le même système de fichiers. Avant d’accepter les connexions, le serveur abandonne les lots sans marqueur de validation et termine les remplacements validés pour tous les projets configurés. Si le serveur ne peut pas terminer un lot validé en cours de fonctionnement, il bloque l’accès au stockage du projet concerné. Corrigez le problème de stockage et redémarrez en conservant le journal intact. Un journal irrécupérable empêche le démarrage. Ne supprimez jamais le journal et ne répétez pas la RPC pour forcer la reprise. Consultez [Services de stockage](<Protocole HTTP.md#services-de-stockage>) pour les règles d’écriture.

Le backend détient un verrou d’instance sur le répertoire de données. Un verrou obsolète laissé par un processus terminé est récupéré automatiquement ; pour un verrou incomplet ou un PID réutilisé, confirmez qu’aucune instance n’est en cours d’exécution avant de supprimer `data/.server.lock` manuellement.

> **Avertissement :** HTTP et WebSocket transmettent les identifiants et les données en clair, et une clé intégrée dans un binaire distribué peut être extraite. La clé de projet partagée donne accès à tous les modules enregistrés de ce projet ; un ID de compte n’est qu’un espace de noms de stockage, pas un utilisateur authentifié. Appliquez l’autorisation des comptes et les règles métier dans le Lua du projet, et déployez TLS et les contrôles d’accès réseau à l’extérieur, via un proxy inverse ou un réseau de confiance.

Poursuivez avec l’[API client native](<API client native.md>) et [Lua serveur et protocole](<Protocole HTTP.md>).
