# Lua serveur et protocole

Node.js gère les connexions, l’authentification des projets, le stockage et la supervision des processus, tandis que les modules Lua 5.4.5 du projet implémentent des instantanés explicites, des RPC sans valeur de retour et des événements nommés. Chaque projet dispose d’un état Lua de référence dans un processus Wasmoon isolé. Il peut lancer des machines virtuelles (VM) supplémentaires pour les salles très sollicitées. Toutes ces VM s’exécutent sans les extensions Standard du client ni les modules natifs. Consultez l’[API client native](<API client native.md>) pour l’utilisation des proxys côté client et [Entrée Lua du projet](<Déploiement et paramètres de l’éditeur.md#entrée-lua-du-projet>) pour les chemins d’entrée.

## Modules Lua du serveur

Le point d’entrée du projet charge les modules du framework depuis `lua/` et les modules du projet depuis son répertoire privé, en enregistrant les modules explicitement :

```lua
local Net = require("Framework.Net")
local Storage = require("Modules.Storage")
local Profile = require("Profile")

Net.RegisterModule("Storage", Storage)
Net.RegisterModule("Profile", Profile)
```

Un module `Profile.lua` de projet peut définir à la fois des lectures et des écritures :

```lua
local Profile = {Rpc = {}}

function Profile.Snapshot(context, params)
    if type(params) ~= "table" or type(params.account) ~= "string" then
        error({code = "InvalidArgument", message = "An account is required."})
    end
    local field = context.Storage:ReadField(params.account, "profile", "name")
    return {name = field.value or "New player"}
end

function Profile.Rpc.SetName(context, account, name)
    if type(name) ~= "string" or #name > 80 then
        error({code = "InvalidArgument", message = "Name must be at most 80 bytes."})
    end
    context.Storage:WriteField(account, "profile", "name", name)
    context:Notify("NameChanged", account)
end

return Profile
```

- **Nommage et enregistrement :** Les noms de modules, de RPC et d’événements sont sensibles à la casse et composés de 1–128 lettres ASCII, chiffres, points, tirets bas ou tirets. Un enregistrement en double fait échouer l’initialisation. Seules les fonctions de la table `Rpc` du module sont appelables à distance ; les modules peuvent omettre `Snapshot` ou `Rpc` s’ils ne les utilisent pas.
- **Instantanés (`Snapshot(context, params)`) :** Reçoit une valeur Lua pure et doit retourner une table ordinaire. Chaque récupération l’invoque à nouveau, avec un accès au stockage en lecture seule et sans émission d’événement. Le serveur ne met en cache ni les proxys clients ni ne réplique automatiquement les changements.
- Les **RPC (`Rpc.FunctionName(context, ...)`)** reçoivent les arguments dans l’ordre, y compris les `nil` intercalés et les `nil` en fin de liste. Le serveur ignore les valeurs de retour. Les appels d’une même connexion s’exécutent dans l’ordre d’envoi. Une opération de l’hôte telle qu’une lecture du stockage suspend la coroutine en cours. Pendant cette attente, une autre connexion ou un temporisateur peut modifier le même module. Utilisez `context` uniquement dans le gestionnaire et la coroutine qui l’ont reçu.

| Membre du contexte | Signification |
| --- | --- |
| `ProjectName`, `ModuleName` | Projet actuel et module enregistré. |
| `VMId` | Chaîne vide dans la VM principale, identifiant attribué à la création dans une VM enfant. |
| `SessionId` | ID opaque de la connexion en ligne actuelle. |
| `PeerAddress` | Adresse TCP réelle du pair ; les en-têtes transférés sont ignorés. |
| `Storage` | Services de stockage confinés à ce projet. |
| `Notify(event, ...)` | Met en file d’attente un événement pour l’appelant. |
| `Send(sessionId, event, ...)` | Met un événement en file pour une session visible de cette VM. Un identifiant vide est invalide. |
| `Multicast(ids, event, ...)` | Envoie l’événement une seule fois à chaque destinataire visible du tableau d’identifiants de session. |
| `Broadcast(event, ...)` | Depuis la VM principale, vise toutes les sessions du projet. Depuis une VM enfant, vise toutes les sessions qui lui sont liées. |
| `JoinChannel(name, sessionId?)`, `LeaveChannel(name, sessionId?)` | Met en file un abonnement ou un désabonnement pour une session visible, par défaut celle de l’appelant. |
| `Publish(name, event, ...)`, `PublishMany(names, event, ...)` | Vise un canal ou l’union des canaux d’un tableau. Les sessions abonnées à plusieurs de ces canaux reçoivent une seule copie. |
| `AdmitWrite(account, category, field)` | Applique l’intervalle configuré uniquement dans la RPC `Storage.WriteField` fournie. |

Appelez les méthodes avec `:`. Si le gestionnaire réussit, l’hôte applique les changements d’abonnement et détermine les destinataires dans l’ordre des appels. Il envoie l’accusé de réception de la RPC avant les événements qui en découlent. En cas d’échec, les événements et changements d’abonnement en attente sont abandonnés. Les modifications des tables Lua, les écritures terminées et les opérations déjà exécutées par l’hôte restent acquises. Les événements portent le nom du module courant. Ils n’actualisent jamais les proxys et ne sont pas conservés pour les destinataires hors ligne.

Chaque VM possède ses propres canaux. Un nom de canal occupe de 1 à 128 octets UTF-8, sans caractère de contrôle, à l’exclusion des noms exacts `.` et `..`. Une session peut rejoindre 256 canaux par VM. Un tableau de destinataires accepte jusqu’à 4 096 entrées. L’hôte supprime les abonnements à la déconnexion ou à la rupture du lien avec la VM et supprime les canaux vides.

Une erreur Lua ordinaire fait échouer la requête avec `ServerFailure`. Les gestionnaires peuvent plutôt lever une table avec `code` (chaîne), `message` (chaîne) et `retryAfterSeconds` (entier positif facultatif) ; les codes doivent commencer par une lettre ASCII suivie d’au plus 63 lettres ou chiffres ASCII (les codes invalides correspondent à `ServerFailure`), tandis que les erreurs de l’hôte conservent leurs codes stables.

La validation et l’autorisation des comptes relèvent du projet, car la clé de projet partagée n’authentifie pas les ID de compte individuels.

- Chaque appel dispose de **10 secondes**, attente en file et auprès de l’hôte comprise, avec un maximum cumulé de **500 ms** d’exécution synchrone. Un dépassement de délai en file, pendant une entrée-sortie ou pendant une exécution interruptible fait échouer cet appel avec `Timeout`. Les paramètres de mémoire et de concurrence figurent dans [Configurer les limites du serveur](<Déploiement et paramètres de l’éditeur.md#configurer-les-limites-du-serveur>).
- Si la VM principale plante, manque de mémoire ou cesse de répondre, l’hôte fait échouer les appels en attente sans les rejouer, supprime les canaux et détruit les VM enfants. Il reconstitue la table des sessions en ligne de la VM principale avec les mêmes connexions et identifiants. Les requêtes échouent pendant la reprise. Une fois la VM redémarrée, l’hôte envoie une [réinitialisation du projet](#messages-websocket). Seules les données métier enregistrées dans le stockage persistent. Si le chargement du script d’entrée échoue, le projet reste indisponible jusqu’à la correction du script et au redémarrage du serveur.
- **Restrictions du bac à sable :** La logique serveur ne peut pas utiliser `io`, `os`, `debug`, `load`, `loadfile`, `dofile` ni le chargement de bibliothèques natives ; toute persistance passe par `context.Storage`.

### Sessions, ticks et temporisateurs

Déclarez les rappels facultatifs dans le module, au même niveau que `Rpc` et `Snapshot`. Les rappels de démarrage et de session s’exécutent dans l’ordre d’enregistrement des modules.

- `OnStart(context, data)` s’exécute après l’initialisation de la table des sessions en ligne, y compris lors d’une reprise. La VM principale reçoit `nil` dans `data`. `Net.GetSession(id)` renvoie une copie de `{SessionId, PeerAddress}` ou `nil`. `Net.ListSessions()` renvoie un tableau de copies.
- `OnConnect(context)` s’exécute lorsqu’une session authentifiée rejoint la VM principale ou qu’une session est liée à une VM enfant. La session figure déjà dans la table. La VM principale termine ce rappel avant l’envoi de `ready`. Lors d’une reprise, les connexions existantes ne déclenchent pas ce rappel.
- `OnDisconnect(context, reason)` s’exécute après le retrait de la session. Le motif est le code de fermeture WebSocket sous forme de chaîne, ou l’une des valeurs `"failed"`, `"unbound"` et `"shutdown"`. En cas de plantage du processus, les rappels de nettoyage ne peuvent pas s’exécuter.
- `OnTick(context, deltaSeconds)` s’exécute à l’intervalle `TickIntervalMs` (50 ms par défaut). L’hôte mesure le temps écoulé en secondes à l’aide d’une horloge monotone et saute les périodes manquées. Deux ticks d’un même module ne se chevauchent jamais. Un module sans ce rappel ne reçoit aucun tick.
- `context:After(ms, callback)` et `context:Every(ms, callback)` renvoient un identifiant de temporisateur à utiliser avec `context:CancelTimer(id)`. Tous les intervalles s’expriment en millisecondes entières de 1 à 2 147 483 647. Une VM peut avoir au maximum 4 096 temporisateurs actifs, ticks compris. Un temporisateur périodique saute les périodes manquées.

Chaque rappel de temporisateur reçoit un nouveau contexte. En dehors des rappels de session, des RPC et des instantanés, `SessionId` et `PeerAddress` sont vides. Pour un envoi différé avec `Send`, conservez uniquement l’identifiant de session de l’appelant. Les gestionnaires d’instantanés ne peuvent ni envoyer des événements, ni programmer des temporisateurs, ni modifier l’état d’exécution du serveur.

### Salles et zones d’intérêt

Les modules Lua facultatifs ci-dessous conservent leur état dans la VM courante. Le projet gère les admissions, les règles de déplacement et le nettoyage.

- `require("Framework.Room").New(channel)` crée une salle associée à un canal dédié. `room:Join(context, id)` et `room:Leave(context, id)` indiquent si la liste des membres a changé. La salle propose aussi les méthodes `Has(id)`, `Members()`, `Count()`, `Broadcast(context, event, ...)` et `Close(context)`. La fermeture retire tous les membres et interdit toute nouvelle admission.
- `require("Framework.AOI").New(cellSize)` crée une grille dont les cellules ont une taille positive et finie. `grid:Update(id, mapId, x, y)` renvoie deux tableaux d’identifiants, celui des sessions entrées dans le voisinage puis celui des sessions qui en sont sorties. Les identifiants de carte sont des chaînes ou des entiers. `grid:Nearby(id)` recense les autres sessions de la cellule courante et de ses huit voisines sur la même carte, en excluant la session indiquée. Passez le résultat à `context:Multicast`. `grid:Remove(id)` retire la session et renvoie ses anciens voisins.

À la déconnexion, appelez `Leave` et `Remove`. Le nettoyage des canaux par l’hôte ne modifie pas les tables Lua du projet.

### VM enfants

Pour une salle qui demande beaucoup de calculs, la VM principale peut créer un processus distinct et lui acheminer les appels de certains modules en conservant la même connexion WebSocket. Dans cet exemple, une RPC de la VM principale vérifie au préalable le droit d’entrée dans la salle. Créez la VM une seule fois, puis liez-lui la session de l’appelant.

```lua
context:CreateVM("arena7", "Arena.lua", {"Battle"}, {round = 1})
context:BindSession("arena7")
```

Le chemin du script d’entrée suit les règles du point d’entrée du projet. Le script doit enregistrer chaque module de la liste (de 1 à 128 entrées) et reçoit les données initiales facultatives dans `OnStart`. Les identifiants de VM respectent les contraintes des noms de compte indiquées ci-dessous. `BindSession(id, sessionId?)` et `UnbindSession(id, sessionId?)` visent par défaut la session de l’appelant. Une session peut être liée à une seule VM enfant. Les RPC et les demandes d’instantanés des modules sélectionnés sont dirigées vers cette VM. Les autres modules continuent de passer par la VM principale. Les événements d’une VM enfant ne peuvent atteindre que les sessions qui lui sont liées.

`context:Post(id, module, data)` met un message de contrôle en file d’attente. La VM principale désigne sa destinataire par l’identifiant de la VM enfant. Une VM enfant utilise `""` pour écrire à la VM principale. Le module destinataire traite le message dans `OnMessage(context, sourceId, data)`. L’acceptation dans la file ne garantit pas que le message a été traité. À la fin d’une partie, transmettez le résultat à la VM principale, enregistrez-le dans le stockage et confirmez explicitement cette écriture avant d’appeler `context:DestroyVM(id)`. Seule la VM principale peut créer ou détruire des VM enfants, leur lier des sessions, rompre ces liens ou écrire des données persistantes.

Si une VM enfant tombe en panne, l’hôte supprime ses liens et ses canaux, fait échouer ses appels et envoie une réinitialisation de cette VM aux sessions qui lui étaient liées. La VM principale reçoit `OnVMLost(context, id)`. Les autres salles continuent de fonctionner.

## Services de stockage

Les noms de projets, de comptes et de catégories dans le système de fichiers utilisent un encodage hexadécimal en minuscules des octets UTF-8 afin de préserver la casse et d’éviter les noms de fichiers réservés et la traversée de chemins. Les ID de compte sont fournis par la logique du jeu : le serveur ne génère pas d’UUID, ne réserve pas d’ID et n’authentifie pas les comptes.

Les noms de compte, de catégorie et de champ acceptent 1–64 octets UTF-8 sans caractères de contrôle, à l’exclusion des noms exacts `.` et `..` ; ils peuvent contenir des barres obliques, contrairement aux noms de projet.

Chaque catégorie est un fichier `.ldata` contenant uniquement des données, avec l’enveloppe `{version:1,data:WireValue}` dont la racine est une table indexée par nom de champ selon l’[encodage étiqueté](#données-lua-et-encodage-réseau) ci-dessous. Le fichier n’est jamais exécuté comme du Lua. Les fichiers de catégorie `.json` existants ne sont ni lus ni convertis ; il n’existe aucun lecteur de compatibilité ni migration automatique.

| Méthode `context.Storage` | Résultat |
| --- | --- |
| `AccountExists(account)` | Booléen : indique si le répertoire du compte existe, y compris un répertoire vide. |
| `ListAccounts(sampleCount, categoryFilter)` | Tableau des noms de comptes éligibles. |
| `ReadField(account, category, field)` | `{found = boolean, value = value}` ; les champs absents retournent `found = false` et `value = nil`. |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`. |
| `WriteField(account, category, field, value)` | `nil` ; remplace le champ, ou le supprime lorsque `value` vaut `nil`. |
| `WriteBatch(changes)` | Renvoie `nil` en cas de succès. Valide en une seule transaction du projet les modifications de champs d’un tableau à indices consécutifs à partir de 1. |

- **Appels et données manquantes :** Appelez les méthodes de `context.Storage` avec `:`. Les lectures ne créent jamais de comptes ; les comptes ou catégories absents produisent des listes vides ou des résultats de champ manquant, tandis que les erreurs d’inspection du système de fichiers et de données corrompues lèvent `StorageFailure`.
- **Liste des comptes (`ListAccounts`) :** `sampleCount` accepte des entiers signés 64 bits non négatifs (`nil` ou `0` retourne tous les comptes correspondants dans l’ordre croissant des octets UTF-8 ; un nombre positif échantillonne des comptes distincts dans un ordre aléatoire, plafonné au nombre de comptes éligibles). `categoryFilter` vérifie la présence d’un fichier `.ldata` régulier sans valider son contenu. Il n’y a pas de curseur : réduisez `sampleCount` si la réponse dépasse la limite de message.
- **Ordre des champs et curseurs (`ListFields`) :** Les champs sont triés dans l’ordre décroissant des octets UTF-8, indépendamment de la locale ou de l’interprétation numérique. `beforeKey = nil` commence la première page ; une clé fournie est une borne supérieure exclusive, qu’elle soit stockée ou non. `limit` vaut `50` par défaut (plage `1–100`). `nextCursor` est la dernière clé retournée quand d’autres champs suivent, ou `nil` sinon (les plages vides retournent des `entries` vides et `nextCursor = nil`).
- **Pagination en direct (`ListFields`) :** La pagination lit les fichiers en direct, sans instantané partagé entre requêtes. Actualisez depuis la première page pour voir les nouvelles clés au-dessus d’un curseur, et utilisez des horodatages de largeur fixe lorsque l’ordre des octets doit représenter le temps.
- **Écritures et atomicité (`WriteField`) :** Les écritures créent le compte et la catégorie au besoin ; écrire `nil` supprime le champ tout en conservant le fichier de catégorie et le répertoire du compte. Les mises à jour d’un même fichier sont sérialisées et validées atomiquement via un fichier temporaire, tandis que des fichiers distincts se mettent à jour indépendamment.
- Chaque fichier de catégorie complet est limité à **1 Mio**, encodage et saut de ligne final inclus. Le serveur ne crée pas de sauvegarde automatique. Une erreur Lua ultérieure ne peut pas annuler une écriture terminée. Un dépassement de délai ou une perte de réponse peut survenir après la validation de l’écriture.

### Protéger les mises à jour partagées

Utilisez `context:WithLocks(keys, callback)` pour lire des données, prendre une décision et écrire le résultat. Tous les gestionnaires qui modifient cet état doivent employer les mêmes clés. Passez de 1 à 64 clés conformes aux règles de nommage des canaux. L’acquisition des verrous suit un ordre déterminé et leur portée se limite à la VM. Ils restent détenus pendant les attentes de l’hôte. En cas de retour, d’échec ou d’annulation, ils sont libérés dès que les opérations en cours sont terminées. Les acquisitions imbriquées sont refusées. L’appelant reçoit les valeurs de retour du rappel.

```lua
context:WithLocks({"player.A", "player.B"}, function()
    local a = context.Storage:ReadField("A", "wallet", "gold").value or 0
    local b = context.Storage:ReadField("B", "wallet", "gold").value or 0
    if a < 10 then
        error({code = "InsufficientGold", message = "Ten gold required."})
    end
    context.Storage:WriteBatch({
        {account = "A", category = "wallet", field = "gold", value = a - 10},
        {account = "B", category = "wallet", field = "gold", value = b + 10}
    })
end)
```

Un lot accepte de 1 à 256 combinaisons distinctes de `account`, `category` et `field`, réparties sur 64 fichiers de catégories au maximum. Les arguments encodés sont limités à 2 Mio. Omettez `value` ou passez `nil` pour supprimer le champ. L’hôte vérifie et prépare les fichiers complets avant de publier le marqueur de validation. Chaque lecture du stockage ou requête de gestion voit l’état qui précède ou qui suit la validation. Des lectures séparées peuvent voir des états différents. Après une interruption, le serveur élimine au démarrage les fichiers préparés pour les lots non validés et termine les remplacements validés avant de traiter les requêtes. Si un remplacement validé échoue, le stockage du projet refuse tout accès jusqu’à la réussite de la reprise.

### Module de stockage fourni

Le module `Modules.Storage` fourni expose ces requêtes d’instantané :

| `params.query` | Paramètres | Instantané |
| --- | --- | --- |
| `"account_exists"` | `account` | `{exists = boolean}` |
| `"accounts"` | `sampleCount`, `categoryFilter` facultatifs | `{accounts = {...}}` |
| `"field"` | `account`, `category`, `field` | `{found = boolean, value = value}` |
| `"fields"` | `account`, `category` ; `beforeKey`, `limit` facultatifs | `{entries = {...}, nextCursor = cursor}` |

Sa RPC `WriteField(account, category, field, value)` applique l’intervalle configuré, écrit le champ et émet `FieldWritten(account, category, field)` vers l’appelant. Les modules personnalisés appellent `context.Storage` directement et implémentent leurs propres règles métier.

### Limites de fréquence d’écriture

La valeur configurée `ipWriteIntervalSeconds` (**180 secondes** par défaut ; consultez [la configuration](<Déploiement et paramètres de l’éditeur.md#configurer-lintervalle-décriture>)) ne s’applique qu’à la RPC `Storage.WriteField` fournie et est partagée entre les comptes et les catégories d’un projet pour une même adresse IP TCP client. Les adresses IPv6 mappées IPv4 se normalisent en IPv4, et `X-Forwarded-For` est ignoré : les clients derrière un même NAT ou proxy inverse partagent donc un seul quota, tandis que des projets distincts conservent des quotas distincts.

L’admission démarre l’intervalle avant l’exécution du stockage : un échec de stockage ultérieur le consomme donc ; les rejets ne prolongent pas l’échéance. `RateLimited` inclut un `retryAfterSeconds` positif arrondi à la seconde supérieure. Les échéances utilisent une horloge monotone et se réinitialisent au redémarrage du service. Les lectures, les vérifications de santé, la gestion et les RPC personnalisées ne consomment pas ce quota, et les RPC personnalisées ne peuvent pas invoquer `AdmitWrite` pour utiliser l’intervalle intégré.

## Données Lua et encodage réseau

Les paramètres, instantanés, événements et valeurs stockées acceptent `nil`, les booléens, les nombres finis, les chaînes d’octets et les tables ordinaires acycliques. Les entiers préservent toute la plage signée 64 bits, les tables peuvent avoir des clés booléennes, numériques et de chaîne mixtes ou clairsemées, `nil` est valide comme argument positionnel (il représente l’absence dans une table) et les tables vides s’encodent comme des tables vides.

Les fonctions, threads, userdata, métatables, références cycliques et clés de table sont rejetés. Les références répétées à une table acyclique s’encodent comme des copies indépendantes, sans préserver l’identité d’objet. Ces règles excluent les instances de classes Ludork et les conteneurs natifs des données réseau.

Les trames transportent du JSON UTF-8 où chaque valeur Lua est encodée comme un tableau étiqueté :

```text
["nil"]
["bool", true]
["int", "9223372036854775807"]
["float", "1.2345678901234567"]
["string", "Ynl0ZXM="]
["table", [[WireKey, WireValue], ...]]
```

Les entiers utilisent un texte décimal exact, les flottants un texte décimal fini en double précision qui survit à l’aller-retour, et les chaînes encodent des octets arbitraires en Base64 canonique. `WireKey` n’accepte que les formes booléenne, entière, flottante ou chaîne ; les clés équivalentes en double (comme l’entier `1` et le flottant `1.0`) sont invalides, et les entrées de table dont la valeur est `nil` sont omises.

Les messages sont limités à **2 Mio**, avec au plus **64 niveaux d’imbrication** et **65 536 nœuds de valeur**. Les tableaux d’arguments des RPC et des événements préservent chaque position `nil`. Les limites s’appliquent à la trame encodée, y compris le Base64 et la surcharge structurelle.

## Messages WebSocket

Connectez-vous à `ws://host:6666/<URL-encoded-project>/api/v1/net`, ou `ws://host:6666/api/v1/net` pour un [domaine lié au projet](<Déploiement et paramètres de l’éditeur.md#lier-un-domaine-à-un-projet>). Les points d’accès HTTPS du navigateur utilisent WSS via leur proxy TLS. Les identifiants n’apparaissent jamais dans les URL, et ni les trames binaires ni la compression de messages ne sont utilisées.

Envoyez `{"type":"auth","key":"<project-key>"}` comme premier message ; le serveur répond `{"type":"ready","version":1}` avant toute trame d’application. L’authentification a une échéance de 10 secondes : un échec ferme la connexion avec le code `4401`, et le client cesse de se reconnecter pour cette session.

Seul le [serveur local de l’éditeur](<Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) attend `{"type":"auth","key":""}` (la trame d’authentification et le champ `key` vide restent obligatoires) ; les services déployés refusent les clés vides.

```text
instantané : {type:"snapshot", id:"1", module:"Profile", params:WireValue}
RPC :        {type:"rpc", id:"2", module:"Profile", name:"SetName", args:[WireValue,...]}
succès :     {type:"result", id:"1", ok:true, data:WireValue}
accusé RPC : {type:"result", id:"2", ok:true}
échec :      {type:"result", id:"2", ok:false, code:"InvalidArgument", message:"..."}
événement :  {type:"event", module:"Profile", event:"NameChanged", args:[WireValue,...]}
```

Les ID de requête sont composés de 1–128 lettres ASCII, chiffres, points, tirets bas ou tirets et doivent être uniques parmi les requêtes en attente d’une connexion (un ID en double encore en attente ferme la connexion). Les échecs de limitation de fréquence peuvent inclure `retryAfterSeconds`. Les acquittements de RPC confirment l’exécution sans valeur de retour métier, et les événements serveur suivent l’acquittement de réussite.

- Chaque connexion accepte jusqu’à 256 requêtes en attente pour un total de 8 Mio. Son tampon de sortie est limité à 8 Mio. Le serveur ferme les connexions lentes et utilise les trames ping/pong pour détecter les connexions interrompues. Les [limites du projet et des gestionnaires](<Déploiement et paramètres de l’éditeur.md#configurer-les-limites-du-serveur>) sont configurables.
- Chaque multidiffusion ou publication sur un canal compte pour un événement. Par VM, les livraisons en attente sont limitées à 65 536 destinataires tous événements confondus et à 64 Mio une fois les copies destinées à chaque session comptabilisées. Lors d’une même validation, l’hôte peut examiner au plus 262 144 destinataires avant élimination des doublons. Le dépassement de l’une de ces limites de livraison fait échouer l’appel avec `RateLimited`.

Le serveur envoie `reset` dans une trame de contrôle indépendante. Une réinitialisation du projet contient une liste de modules vide. Celle d’une VM enfant précise `"scope":"child"` et énumère les modules acheminés vers cette VM. Avant de reprendre les requêtes concernées, renvoyez le jeton opaque dans `reset_ack`. Le serveur ferme la connexion s’il ne reçoit pas l’accusé de réception correspondant dans les 10 secondes. Le [client natif s’en charge automatiquement](<API client native.md#gérer-une-réinitialisation-du-serveur>).

```text
serveur → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → serveur  {"type":"reset_ack","token":"<uuid>"}
```

## Santé HTTP et gestion en lecture seule

La base de l’API HTTP est `http://host:6666/<project>/api/v1` (ou `http://host:6666/api/v1` pour un domaine lié au projet). `GET /health` ne nécessite aucune clé et retourne `{"service":"LudorkServer","project":"MyGame"}` : une URL nommant un projet exige exactement ce projet, tandis qu’une URL sans projet accepte tout nom de projet non vide.

Les requêtes et les écritures de données utilisent les API de modules WebSocket ; il n’existe aucun point d’accès REST de compte ou de champ ni de jeton d’écriture.

Dans les services déployés, `GET /health` autorise les requêtes cross-origin du navigateur via `Access-Control-Allow-Origin: *` (les clients navigateur omettent les identifiants) ; le mode local omet CORS et restreint les requêtes navigateur au service local. Cette permission cross-origin ne s’applique qu’à la route publique de santé.

Les routes de gestion se trouvent sous `/admin`. Le service Node.js de production sur le port `3333` sert le site web construit et relaie les requêtes API de même origine vers le port `6666` ; le backend impose l’authentification et n’active pas CORS pour la gestion.

En lancement local, envoyez `{"key":"","password":""}` avec l’en-tête `X-Ludork-Admin: 1` et conservez le cookie de session ; un service déployé exige deux identifiants non vides.

| Méthode et chemin sous `/admin` | Exigence | Corps en cas de succès |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` et `X-Ludork-Admin: 1` | `{"project":"MyGame"}`, plus un cookie de session. |
| `GET /session` | Cookie de session | `{"project":"MyGame"}` |
| `POST /logout` | Cookie de session et `X-Ludork-Admin: 1` | `{}`, efface le cookie. |
| `GET /status` | Cookie de session | Vue d’ensemble de l’exécution du projet (`project`, `localMode`, `uptimeSeconds`, `lua`, `network`, `policy` et résumé `storage`). |
| `GET /accounts` | Cookie de session ; `?category=<name>` facultatif | `{"accounts":["player-1"]}` (filtré sur les comptes contenant `<name>.ldata` lorsque `category` est fourni). |
| `GET /accounts/:account/categories` | Cookie de session | `{"categories":["profile"]}` |
| `GET /accounts/:account/categories/:category` | Cookie de session | `{value:WireValue, sizeBytes:number, updatedAt:string}` pour la table de la catégorie et les métadonnées du fichier. |
| `GET /search` | Cookie de session ; `q`, `account`, `category`, `field`, `type` et `limit` (`1–200`, `50` par défaut) facultatifs | Correspondances bornées multi-comptes (`matches`, `scannedAccounts`, `scannedFiles`, `skippedFiles`, `truncated`) ; limité à 500 fichiers et 1,5 seconde par requête. |

Encodez chaque paramètre de chemin comme un seul segment d’URL. Les sessions sont liées au projet, expirent au bout de huit heures et sont invalidées par la déconnexion ou le redémarrage du backend ; les cookies sont `HttpOnly`, `SameSite=Strict` et limités à l’API de gestion du projet.

Les réponses définissent `Cache-Control: no-store`, et le frontend ne stocke jamais d’identifiants dans le stockage du navigateur (uniquement des préférences d’interface non sensibles comme le thème). Il n’existe aucune API de gestion d’écriture ou de suppression ; la visionneuse affiche les entiers exacts, les clés typées et les chaînes d’octets échappées.

Les réponses HTTP non 2xx incluent `code`, `message` et `retryAfterSeconds` facultatif. Les statuts courants sont `400` (`InvalidArgument`), `401`/`403` (`AuthenticationFailed`), `404` (`InvalidArgument` pour les ressources manquantes), `429` (`RateLimited`, qui définit aussi `Retry-After`) et `500` (`StorageFailure` ou `ServerFailure`). Les échecs d’invocation WebSocket utilisent des trames de résultat plutôt que des codes de statut HTTP.

Le trafic HTTP et WebSocket n’est pas chiffré, et une clé partagée donne accès aux modules enregistrés du projet. Passez en revue la [frontière de confiance du déploiement](<Déploiement et paramètres de l’éditeur.md#gestion-et-limites-opérationnelles>) avant d’exposer le service.
