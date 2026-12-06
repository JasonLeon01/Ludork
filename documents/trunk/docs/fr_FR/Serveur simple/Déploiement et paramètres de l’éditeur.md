# Serveur simple : déploiement et paramètres de l’éditeur

Ludork Server est un service Node.js facultatif doté d’une couche logique Lua qui fournit des instantanés de données explicites, des RPC sans valeur de retour et des événements en ligne via WebSocket. Les données de compte sont stockées dans des fichiers de catégorie `.ldata` contenant uniquement des données et consultées via un site web de gestion en lecture seule ; le code de gameplay décide quoi récupérer, actualiser ou écrire, et le service ne synchronise pas automatiquement l’état multijoueur et ne remplace pas les sauvegardes locales.

Déployez le backend et le frontend de gestion sur un serveur ou une instance de test distincte ; les clients de jeu n’ont besoin que d’une URL de serveur et d’une clé de projet, sans installation locale de Node.js. La configuration de l’intégration côté client nécessite un projet **C++ Source**. Un projet **Standalone** converti peut utiliser des paramètres serveur compilés dans son runtime, tout en masquant les deux menus de configuration du serveur.

## Obtenir le paquet du serveur

Ouvrez [Ludork Releases](https://github.com/JasonLeon01/Ludork/releases) et téléchargez `LudorkServer-<version>.tar.gz` dans les **Assets** de la release. Sa version correspond à celle des paquets de l’éditeur de la même release (par exemple, l’éditeur en version `1.0.0` utilise `LudorkServer-1.0.0.tar.gz`). Les artefacts CI temporaires utilisent `LudorkServer-<SHA-du-commit-Server-sur-40-caractères>.tar.gz`.

Le serveur est distribué indépendamment. Les paquets de l’éditeur, de développement comme de release, ne contiennent aucun répertoire Server ni archive ; téléchargez l’archive séparément et extrayez-la dans un emplacement de déploiement dédié. Installer ou exécuter l’éditeur ne démarre pas le serveur.

L’archive contient le backend JavaScript compilé, le site web de gestion de production, les modules et déclarations Lua, les scripts de déploiement et de démarrage, ainsi que les manifestes de dépendances de production verrouillés, sous `LudorkServer/`. Elle ne contient ni `node_modules` installés, ni identifiants de projet, ni données utilisateur. Sur Linux, extrayez l’archive et entrez dans le répertoire :

```sh
tar -xzf LudorkServer-1.0.0.tar.gz
cd LudorkServer
```

Pour compiler vous-même depuis la branche `Server`, installez Node.js 24, exécutez `npm ci` et `npm run build` dans ce checkout, puis copiez `dist/LudorkServer` vers un répertoire de déploiement distinct. La compilation produit le backend et assemble le site web de gestion avec Vite. Consultez le [README du serveur](https://github.com/JasonLeon01/Ludork/blob/Server/README.md) pour le développement depuis les sources.

> **Important :** Les scripts de déploiement et de démarrage refusent de s’exécuter dans un checkout de sources, et une nouvelle compilation refuse d’écraser une sortie contenant `config/`, `data/`, `projects/` ou `logs/`. Gardez toujours les instances déployées en dehors de `dist/LudorkServer`.

## Déployer et démarrer

Installez **Node.js 24 avec npm** sur le serveur. Dans le répertoire extrait, exécutez :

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

Le déploiement crée `projects/<nom-du-projet-en-hexadécimal>/Main.lua`, qui enregistre initialement `Modules.Storage`. Le nom du répertoire est l’encodage hexadécimal en minuscules des octets UTF-8 du projet (affiché pendant le déploiement). Placez-y les modules Lua appartenant au projet : le serveur charge les modules du framework depuis `lua/` et les modules du projet depuis ce répertoire privé, et n’envoie jamais les sources du projet aux clients de jeu ni ne les sert depuis le site web de gestion.

Chaque objet de projet dans `config/projects.json` peut définir `luaEntry` (`Main.lua` par défaut) vers un chemin `.lua` relatif à l’intérieur du répertoire de ce projet, avec des séparateurs `/`. Les chemins absolus, les segments vides, `.` ou `..`, les barres obliques inverses, les deux-points, les caractères de contrôle et les chemins de plus de 512 octets UTF-8 sont rejetés. Un redéploiement préserve à la fois `luaEntry` et le fichier d’entrée existant. Redémarrez le serveur après avoir modifié les sources ou `luaEntry`.

Le Lua du serveur utilise du Lua 5.4 ordinaire, sans les modules client Standard, `Engine` ni `GlobalCore`. Les déclarations publiques se trouvent sous `lua/stub` avec un `.emmyrc.json` propre au serveur ; les fichiers de déclaration et les répertoires `stub` sont exclus à l’exécution. Consultez [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>) pour l’enregistrement des modules, les services du contexte et les limites d’exécution.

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

Dans un projet **C++ Source**, ouvrez **Jeu → Paramètres du serveur de test**, activez le serveur Ludork et saisissez l’URL et la clé de test. L’URL par défaut est `http://localhost:6666/<nom-du-répertoire-du-projet>`, avec le nom du répertoire encodé pour l’URL. Sélectionnez **Confirmer** pour enregistrer ou **Annuler** pour abandonner les modifications. Cette boîte de dialogue ne configure que le client ; déployez et démarrez vous-même le serveur de test.

Les paramètres sont stockés localement dans `~/Ludork/.localserver/<nom-du-répertoire-du-projet>/test.json` sous Windows et macOS, y compris lors de l’exécution depuis un checkout du dépôt (`~` est le répertoire personnel de l’utilisateur actuel) :

```json
{
  "enabled": true,
  "url": "http://localhost:6666/MyGame",
  "key": "test-project-key"
}
```

Ces paramètres locaux (y compris la clé de test en clair) sont ignorés par Git et ne sont jamais écrits dans `Main.proj` ni dans Lua. Les projets qui partagent le même nom de répertoire partagent ce fichier ; un fichier absent ou `"enabled": false` désactive l’intégration.

**Compiler** produit la version Debug et **Lancer** exécute la version Debug. Modifier les paramètres effectifs nécessite une nouvelle compilation native : relancez donc **Compiler** ou sélectionnez **Compiler et lancer**. Les builds Debug lisent le fichier local via `LUDORK_SERVER_CONFIG_FILE`.

## Configurer un client empaqueté

Dans **Fichier → Empaqueter le projet**, activez **Activer le serveur Ludork** et saisissez l’URL et la clé de production. Chaque fenêtre Empaqueter nouvellement ouverte démarre désactivée avec des champs vides ; les paramètres de production ne sont jamais mis en cache ni copiés depuis les paramètres de test.

Utilisez `http://host:6666/project` (ou `http://host:6666` lorsque `host` est [lié au projet](#lier-un-domaine-à-un-projet)), sans `/api/v1`, identifiants, paramètres de requête ni fragment. Les clients natifs utilisent HTTP/WS ; la cible WebGL accepte aussi HTTPS et en déduit WSS.

Une page de jeu HTTPS exige un point d’accès serveur HTTPS/WSS ; le client rejette HTTP/WS (y compris `localhost`) avant d’envoyer une requête. Terminez TLS via un proxy inverse placé devant le serveur HTTP et transférez à la fois les routes du projet et les montées de version WebSocket.

Les vérifications de santé du navigateur sont des requêtes publiques sans identifiants et autorisent l’accès cross-origin ; les API de gestion sont restreintes à leur site web de même origine. Les clients natifs et navigateur s’authentifient tous deux via le premier message WebSocket décrit dans [Messages WebSocket](<Protocole HTTP.md#messages-websocket>). Gardez les builds client et serveur alignés sur ce protocole.

La [conversion en projet Standalone](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) offre la même configuration Release à activer explicitement. Le projet modifiable converti utilise cette connexion compilée, qui ne peut pas être changée sans une autre compilation **C++ Source**.

Empaqueter compile toujours en **Release** (y compris les paquets de test internes marqués dev) et ignore `LUDORK_SERVER_CONFIG_FILE`. Pour l’empaquetage en CLI ou en CI, fournissez `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` et `LUDORK_SERVER_KEY` dans l’environnement du processus ; omettez `LUDORK_SERVER_ENABLED` ou fixez-le à `0` pour désactiver l’intégration. Récupérez les valeurs de production depuis un magasin de secrets plutôt que d’intégrer des littéraux dans des commandes versionnées.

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

Ouvrez le site web de gestion et connectez-vous avec la clé de projet et le mot de passe de gestion. Il prend en charge le filtrage des comptes, la sélection de catégorie, l’inspection des valeurs Lua typées (y compris les entiers exacts et les chaînes d’octets échappées), l’actualisation et la déconnexion. Consultez [Gestion en lecture seule](<Protocole HTTP.md#santé-http-et-gestion-en-lecture-seule>) pour la portée des cookies et l’expiration des sessions.

Le répertoire `config/` généré, les sources Lua privées de `projects/`, les données utilisateur de `data/`, les journaux et les dépendances installées sont exclus du paquet de serveur distribué. Sauvegardez vous-même `config/`, `projects/` et `data/`, et restreignez-y l’accès local.

Le backend détient un verrou d’instance sur le répertoire de données. Un verrou obsolète laissé par un processus terminé est récupéré automatiquement ; pour un verrou incomplet ou un PID réutilisé, confirmez qu’aucune instance n’est en cours d’exécution avant de supprimer `data/.server.lock` manuellement.

> **Avertissement :** HTTP et WebSocket transmettent les identifiants et les données en clair, et une clé intégrée dans un binaire distribué peut être extraite. La clé de projet partagée donne accès à tous les modules enregistrés de ce projet ; un ID de compte n’est qu’un espace de noms de stockage, pas un utilisateur authentifié. Appliquez l’autorisation des comptes et les règles métier dans le Lua du projet, et déployez TLS et les contrôles d’accès réseau à l’extérieur, via un proxy inverse ou un réseau de confiance.

Poursuivez avec l’[API client native](<API client native.md>) et [Lua serveur et protocole](<Protocole HTTP.md>).