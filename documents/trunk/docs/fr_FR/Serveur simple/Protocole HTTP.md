# Lua serveur et protocole

Node.js gère les connexions, l’authentification des projets, le stockage et la supervision des processus, tandis que les modules Lua 5.4.5 du projet implémentent des instantanés explicites, des RPC avec résultats, des messages à sens unique et des événements nommés. Chaque projet dispose d’un état Lua de référence dans un processus Wasmoon isolé. Il peut lancer des machines virtuelles (VM) supplémentaires pour les salles très sollicitées. Toutes ces VM s’exécutent sans les extensions Standard du client ni les modules natifs. Consultez l’[API client native](<API client native.md>) pour l’utilisation des proxys côté client et [Entrée Lua du projet](<Déploiement et paramètres de l’éditeur.md#entrée-lua-du-projet>) pour les chemins d’entrée.

## Modules Lua du serveur

Dans le modèle **Vide**, `Main.lua` charge uniquement `Framework.Net` et n’enregistre aucun module distant. Pour exposer une fonctionnalité, créez un module à côté du script d’entrée et enregistrez-le dans ce script. Cet exemple suppose que le projet fournit un module `Login` comme indiqué dans [Identité du joueur](#identité-du-joueur).

```lua
local Net = require("Framework.Net")
local Login = require("Login")
local Profile = require("Profile")

Net.RegisterModule("Login", Login)
Net.RegisterModule("Profile", Profile)
```

Le module `Profile.lua` ci-dessous utilise le compte lié à la connexion de l’appelant. Il enregistre un nom et un numéro de révision dans un même champ. Les valeurs renvoyées par l’instantané et la RPC peuvent alimenter le [proxy du client](<API client native.md>). Les autres connexions authentifiées pour ce compte peuvent utiliser l’événement pour mettre à jour leur propre proxy.

```lua
local Profile = {Rpc = {}, Send = {}}

function Profile.Snapshot(context)
    local field = context.Storage:ReadField(context.AccountId, "profile", "details")
    return field.value or {name = "New player", revision = 0}
end

function Profile.Rpc.SetName(context, name)
    if type(name) ~= "string" or #name > 80 then
        error({code = "InvalidArgument", message = "Name must be at most 80 bytes."})
    end
    return context:WithLocks({"profile." .. context.AccountId}, function()
        local revision = Profile.Snapshot(context).revision + 1
        context.Storage:WriteField(context.AccountId, "profile", "details", {name = name, revision = revision})
        context:Publish("profile." .. context.AccountId, "NameChanged", revision, name)
        return name, revision
    end)
end

function Profile.Send.Typing(context, active)
    if type(active) == "boolean" then
        context:Publish("profile." .. context.AccountId, "Typing", active)
    end
end

return Profile
```

- Au démarrage, enregistrez chaque module sous un nom unique sensible à la casse. Les noms de modules, de gestionnaires et d’événements contiennent de 1 à 128 lettres ASCII, chiffres, points, traits de soulignement ou traits d’union.
- `Snapshot(context, params)` reçoit une valeur Lua et doit renvoyer une table ordinaire. Chaque requête appelle le gestionnaire avec un accès en lecture seule au stockage, sans possibilité d’émettre des événements.
- `Rpc.FunctionName(context, ...)` traite les appels `CallAsync`. Cette fonction peut renvoyer plusieurs valeurs Lua, y compris des `nil` intercalés ou en fin de liste.
- `Send.FunctionName(context, ...)` traite les messages à sens unique. Le serveur ignore les valeurs de retour et n’envoie aucune trame de résultat ou d’erreur. Les refus et les échecs de traitement incrémentent le compteur des envois en échec. Pour ces messages, le répartiteur ne recherche jamais de RPC, de gestionnaire d’instantanés ni de rappel du cycle de vie.

Les appels d’une même connexion s’exécutent dans l’ordre d’envoi. Une opération de l’hôte suspend la coroutine en cours. Pendant cette attente, une autre connexion ou un temporisateur peut modifier le module. Utilisez le contexte uniquement dans le gestionnaire et la coroutine qui l’ont reçu.

| Membre du contexte | Signification |
| --- | --- |
| `ProjectName`, `ModuleName` | Projet actuel et module enregistré. |
| `VMId` | Chaîne vide dans la VM principale, identifiant attribué à la création dans une VM enfant. |
| `SessionId` | ID opaque de la connexion en ligne actuelle. |
| `PeerAddress`, `ClientAddress` | Adresse du pair TCP et adresse effective du client après [prise en compte des proxys de confiance](<Déploiement et paramètres de l’éditeur.md#proxys-de-confiance-et-clés-hmac>). |
| `AccountId` | Compte lié à cette connexion ou `nil` avant l’authentification du joueur. |
| `BindAccount(accountId)`, `Crypto` | [Identité du joueur et fonctions cryptographiques](#identité-du-joueur). |
| `Storage` | Services de stockage confinés à ce projet. |
| `Notify(event, ...)` | Met en file d’attente un événement pour l’appelant. |
| `Send(sessionId, event, ...)` | Met un événement en file pour une session visible de cette VM. Un identifiant vide est invalide. |
| `Multicast(ids, event, ...)` | Envoie l’événement une seule fois à chaque destinataire visible du tableau d’identifiants de session. |
| `Broadcast(event, ...)` | Depuis la VM principale, vise toutes les sessions du projet. Depuis une VM enfant, vise toutes les sessions qui lui sont liées. |
| `JoinChannel(name, sessionId?)`, `LeaveChannel(name, sessionId?)` | Met en file un abonnement ou un désabonnement pour une session visible, par défaut celle de l’appelant. |
| `Publish(name, event, ...)`, `PublishMany(names, event, ...)` | Vise un canal ou l’union des canaux d’un tableau. Les sessions abonnées à plusieurs de ces canaux reçoivent une seule copie. |

Appelez les méthodes avec `:`. Si le gestionnaire réussit, l’hôte applique les changements d’abonnement et détermine les destinataires dans l’ordre des appels. Il envoie le résultat de la RPC avant les événements qui en découlent. En cas d’échec, les événements et changements d’abonnement en attente sont abandonnés. Les modifications des tables Lua, les écritures terminées et les opérations déjà exécutées par l’hôte restent acquises. Les événements portent le nom du module courant. Ils n’actualisent jamais les proxys et ne sont pas conservés pour les destinataires hors ligne.

Chaque VM possède ses propres canaux. Un nom de canal occupe de 1 à 128 octets UTF-8, sans caractère de contrôle, à l’exclusion des noms exacts `.` et `..`. Une session peut rejoindre 256 canaux par VM. Un tableau de destinataires accepte jusqu’à 4 096 entrées. L’hôte supprime les abonnements à la déconnexion ou à la rupture du lien avec la VM et supprime les canaux vides.

Pour un instantané ou une RPC, une erreur Lua ordinaire fait échouer la requête avec `ServerFailure`. Un gestionnaire peut aussi lever une table contenant deux chaînes `code` et `message`, et éventuellement un entier positif `retryAfterSeconds`. Le code doit commencer par une lettre ASCII suivie d’au plus 63 lettres ou chiffres ASCII. Les codes invalides deviennent `ServerFailure`. Les erreurs de l’hôte conservent leurs codes stables.

- Chaque appel dispose de **10 secondes**, attente en file et auprès de l’hôte comprise, avec un maximum cumulé de **500 ms** d’exécution synchrone. Un dépassement de délai en file, pendant une entrée-sortie ou pendant une exécution interruptible fait échouer cet appel avec `Timeout`. Les paramètres de mémoire et de concurrence figurent dans [Configurer les limites du serveur](<Déploiement et paramètres de l’éditeur.md#configurer-les-limites-du-serveur>).
- Si la VM principale plante, manque de mémoire ou cesse de répondre, l’hôte fait échouer les appels en attente sans les rejouer, supprime les canaux et détruit les VM enfants. Il reconstitue la table des sessions en ligne de la VM principale en conservant les connexions, les identifiants de session et les liens avec les comptes vérifiés. Les requêtes échouent pendant la reprise. Une fois la VM redémarrée, l’hôte envoie une [réinitialisation du projet](#messages-websocket). Seules les données métier enregistrées dans le stockage persistent. Si le chargement du script d’entrée échoue, le projet reste indisponible jusqu’à la correction du script et au redémarrage du serveur.
- **Restrictions du bac à sable :** La logique serveur ne peut pas utiliser `io`, `os`, `debug`, `load`, `loadfile`, `dofile` ni le chargement de bibliothèques natives ; toute persistance passe par `context.Storage`.

### Identité du joueur

La clé partagée du projet permet de négocier la connexion WebSocket. Au début d’une nouvelle connexion, `AccountId == nil`. Chaque module exige un compte lié pour les instantanés, les RPC et les messages à sens unique, sauf s’il déclare explicitement `AllowAnonymous = true`. Cette option concerne **tous les gestionnaires distants du module**. Séparez donc le module public de connexion des modules privés du jeu. Avant l’authentification, les appels protégés renvoient `AuthenticationRequired` et les messages à sens unique protégés sont refusés sans réponse.

Le projet détermine comment valider les identifiants et quelles ressources le joueur peut consulter ou modifier. Dans cet exemple par mot de passe, le projet a déjà enregistré une empreinte produite par `PasswordHash`. Le module de connexion peut la vérifier ainsi.

```lua
local Login = {AllowAnonymous = true, Rpc = {}}

function Login.Rpc.Authenticate(context, account, password)
    local record = context.Storage:ReadField(account, "login", "passwordHash")
    if not record.found or not context.Crypto:PasswordVerify(password, record.value) then
        error({code = "InvalidCredential", message = "Login failed."})
    end
    context:BindAccount(account)
    context:JoinChannel("profile." .. context.AccountId)
    return context.AccountId
end

return Login
```

Seule une RPC de la VM principale peut lier un compte à sa propre connexion. La liaison prend effet immédiatement. Un nouvel appel avec le même identifiant réussit, mais le changement d’identité échoue. Vérifiez les identifiants avant d’établir le lien. L’hôte transmet l’identifiant du compte à la VM enfant et le restaure au redémarrage de la VM principale. Une réinitialisation vide les canaux. Le projet doit donc rétablir les abonnements. La fermeture de la connexion supprime le lien avec le compte. Utilisez l’[API du client](<API client native.md>) pour authentifier une nouvelle connexion. Le projet décide si plusieurs connexions peuvent partager un compte.

| Méthode de `context.Crypto` | Comportement |
| --- | --- |
| `RandomBytes(length)` | Renvoie de 1 à 4096 octets aléatoires de qualité cryptographique. |
| `PasswordHash(password)` | Renvoie une empreinte scrypt salée d’un mot de passe de 1 à 4096 octets. L’hôte utilise N=32768, r=8, p=3, un sel de 16 octets et une sortie de 32 octets. |
| `PasswordVerify(password, hash)` | Indique si le mot de passe correspond à une empreinte de ce format. |
| `HmacSha256(keyName, message)` | Renvoie le code d’authentification brut de 32 octets pour un message d’au plus 65536 octets, à l’aide d’un [secret géré par l’hôte](<Déploiement et paramètres de l’éditeur.md#proxys-de-confiance-et-clés-hmac>). |
| `TimingSafeEqual(a, b)` | Compare deux chaînes de 4096 octets au maximum chacune. Si les longueurs diffèrent, renvoie immédiatement false. Sinon, la comparaison se fait en temps constant. |

Appelez ces fonctions avec `:`. Deux opérations sur les mots de passe peuvent s’exécuter simultanément. Chaque couple projet et adresse client dispose de cinq tentatives, avec renouvellement d’une tentative toutes les dix secondes. Les demandes de passage au protocole WebSocket peuvent atteindre 2048 par rafale pour ce même couple. Une demande supplémentaire est autorisée toutes les 8 ms. Appliquez les limites propres au jeu dans les scripts Lua du projet. Utilisez HTTPS/WSS pour transmettre des identifiants.

### Sessions, ticks et temporisateurs

Déclarez les rappels facultatifs dans le module, au même niveau que `Rpc` et `Snapshot`. Les rappels de démarrage et de session s’exécutent dans l’ordre d’enregistrement des modules.

- `OnStart(context, data)` s’exécute après l’initialisation de la table des sessions en ligne, y compris lors d’une reprise. La VM principale reçoit `nil` dans `data`. `Net.GetSession(id)` renvoie une copie de `{SessionId, PeerAddress, ClientAddress, AccountId}` ou `nil`. `Net.ListSessions()` renvoie un tableau de copies.
- `OnConnect(context)` s’exécute lorsqu’une connexion au projet rejoint la VM principale ou qu’une session est liée à une VM enfant. La session figure déjà dans la table. La VM principale termine ce rappel avant l’envoi de `ready`. Lors d’une reprise, les connexions existantes ne déclenchent pas ce rappel.
- `OnDisconnect(context, reason)` s’exécute après le retrait de la session. Le motif est le code de fermeture WebSocket sous forme de chaîne, ou l’une des valeurs `"failed"`, `"unbound"` et `"shutdown"`. En cas de plantage du processus, les rappels de nettoyage ne peuvent pas s’exécuter.
- `OnTick(context, deltaSeconds)` s’exécute à l’intervalle `TickIntervalMs` (50 ms par défaut). L’hôte mesure le temps écoulé en secondes à l’aide d’une horloge monotone et saute les périodes manquées. Deux ticks d’un même module ne se chevauchent jamais. Un module sans ce rappel ne reçoit aucun tick.
- `context:After(ms, callback)` et `context:Every(ms, callback)` renvoient un identifiant de temporisateur à utiliser avec `context:CancelTimer(id)`. Tous les intervalles s’expriment en millisecondes entières de 1 à 2 147 483 647. Une VM peut avoir au maximum 4 096 temporisateurs actifs, ticks compris. Un temporisateur périodique saute les périodes manquées.

Chaque rappel de temporisateur reçoit un nouveau contexte. En dehors des rappels de session, des RPC, des gestionnaires de messages à sens unique et des instantanés, `SessionId` et `PeerAddress` sont vides. Pour un envoi différé avec `Send`, conservez uniquement l’identifiant de session de l’appelant. Les gestionnaires d’instantanés ne peuvent ni envoyer des événements, ni programmer des temporisateurs, ni modifier l’état d’exécution du serveur.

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

Le chemin du script d’entrée suit les règles du point d’entrée du projet. Le script doit enregistrer chaque module de la liste (de 1 à 128 entrées) et reçoit les données initiales facultatives dans `OnStart`. Les identifiants de VM respectent les contraintes des noms de compte indiquées ci-dessous. `BindSession(id, sessionId?)` et `UnbindSession(id, sessionId?)` visent par défaut la session de l’appelant. Une session peut être liée à une seule VM enfant. Les RPC, les messages à sens unique et les demandes d’instantanés des modules sélectionnés sont dirigées vers cette VM. Les autres modules continuent de passer par la VM principale. Les événements d’une VM enfant ne peuvent atteindre que les sessions qui lui sont liées.

`context:Post(id, module, data)` met un message de contrôle en file d’attente. La VM principale désigne sa destinataire par l’identifiant de la VM enfant. Une VM enfant utilise `""` pour écrire à la VM principale. Le module destinataire traite le message dans `OnMessage(context, sourceId, data)`. L’acceptation dans la file ne garantit pas que le message a été traité. À la fin d’une partie, transmettez le résultat à la VM principale, enregistrez-le dans le stockage et confirmez explicitement cette écriture avant d’appeler `context:DestroyVM(id)`. Seule la VM principale peut créer ou détruire des VM enfants, leur lier des sessions, rompre ces liens ou écrire des données persistantes.

Si une VM enfant tombe en panne, l’hôte supprime ses liens et ses canaux, fait échouer ses appels et envoie une réinitialisation de cette VM aux sessions qui lui étaient liées. La VM principale reçoit `OnVMLost(context, id)`. Les autres salles continuent de fonctionner.

## Services de stockage

Seul le code Lua du serveur a accès à `context.Storage`. Les noms de compte, de catégorie et de champ acceptent de 1 à 64 octets UTF-8 sans caractère de contrôle, à l’exclusion des noms exacts `.` et `..`. Ils peuvent contenir des barres obliques. Dans le stockage, le compte constitue un espace de noms. Le code du projet doit en contrôler l’accès, par exemple en utilisant `context.AccountId` pour identifier le propriétaire sans se fier à un identifiant fourni par le client.

Chaque champ contient une [valeur Lua binaire](#données-lua-et-encodage-réseau) de **1 Mio** au maximum, encodage compris. La limite s’applique par champ. Une catégorie peut s’étendre sur plusieurs fragments d’instantanés. Pour les répertoires de données et les sauvegardes, consultez [Déploiement et reprise](<Déploiement et paramètres de l’éditeur.md#gestion-et-limites-opérationnelles>).

| Méthode `context.Storage` | Résultat |
| --- | --- |
| `AccountExists(account)` | Indique si le compte existe, même si ses catégories sont vides. |
| `ListAccounts(sampleCount, categoryFilter)` | Tableau des noms de comptes éligibles. |
| `ListAccountsPage(categoryFilter, after, limit)` | `{accounts = {...}, nextCursor = cursor}`, dans l’ordre croissant des octets UTF-8, strictement après le curseur. |
| `ReadField(account, category, field)` | `{found = boolean, value = value}` ; les champs absents retournent `found = false` et `value = nil`. |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`. |
| `WriteField(account, category, field, value)` | `nil` ; remplace le champ, ou le supprime lorsque `value` vaut `nil`. |
| `WriteBatch(changes)` | Renvoie `nil` en cas de succès. Valide en une seule transaction du projet les modifications de champs d’un tableau à indices consécutifs à partir de 1. |

- **Appels et données manquantes :** Appelez les méthodes de `context.Storage` avec `:`. Les lectures ne créent jamais de comptes ; les comptes ou catégories absents produisent des listes vides ou des résultats de champ manquant, tandis que les erreurs d’inspection du système de fichiers et de données corrompues lèvent `StorageFailure`.
- **Liste des comptes (`ListAccounts`)** — `sampleCount` accepte les entiers signés 64 bits non négatifs. Avec `nil` ou `0`, le résultat contient tous les comptes correspondants dans l’ordre croissant des octets UTF-8. Une valeur positive sélectionne au hasard des comptes distincts, dans un ordre aléatoire et dans la limite du nombre de comptes éligibles. Le filtre facultatif `categoryFilter` retient les comptes contenant cette catégorie. Pour les grandes listes, utilisez `ListAccountsPage` avec `nil` comme premier curseur. Sa limite vaut 50 par défaut et accepte de 1 à 100 éléments.
- **Ordre des champs et curseurs (`ListFields`) :** Les champs sont triés dans l’ordre décroissant des octets UTF-8, indépendamment de la locale ou de l’interprétation numérique. `beforeKey = nil` commence la première page ; une clé fournie est une borne supérieure exclusive, qu’elle soit stockée ou non. `limit` vaut `50` par défaut (plage `1–100`). `nextCursor` est la dernière clé retournée quand d’autres champs suivent, ou `nil` sinon (les plages vides retournent des `entries` vides et `nextCursor = nil`).
- **Pagination en direct (`ListFields`) :** La pagination lit les champs dans leur état courant, sans instantané partagé entre requêtes. Actualisez depuis la première page pour voir les nouvelles clés au-dessus d’un curseur, et utilisez des horodatages de largeur fixe lorsque l’ordre des octets doit représenter le temps.
- Seuls les gestionnaires de la VM principale autres que ceux des instantanés peuvent écrire. Les écritures créent les comptes et les catégories manquants. Une valeur `nil` supprime le champ et conserve le compte et la catégorie. L’hôte confirme les écritures après la [validation groupée sur disque](#protéger-les-mises-à-jour-partagées). Une erreur Lua ultérieure ne peut pas les annuler.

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

Un lot accepte de 1 à 256 combinaisons distinctes de `account`, `category` et `field`, réparties sur 64 couples compte et catégorie au maximum dans un même projet. Les arguments encodés transmis à l’hôte doivent tenir dans 2 Mio. Omettez `value` ou fournissez `nil` pour supprimer un champ.

Si le processus d’écriture est libre, il démarre immédiatement. Pendant ses attentes d’entrées-sorties, le groupe suivant peut réunir jusqu’à 256 transactions en file d’attente ou 4 Mio d’enregistrements du journal. Une fois le journal complété et synchronisé, chaque transaction est publiée intégralement avant confirmation. Une lecture ou une requête de gestion ne peut observer une transaction partiellement publiée. Deux lectures distinctes peuvent voir des états différents. En cas d’échec de synchronisation, le projet refuse les écritures suivantes. Un dépassement de délai ou une perte de réponse peut survenir après la validation. Vérifiez l’état du jeu avant de décider de réessayer.

## Données Lua et encodage réseau

Les échanges du jeu et les champs stockés utilisent le même encodage binaire des valeurs Lua. Tous les nombres sur plusieurs octets sont en petit-boutiste. `u8` et `u32` désignent des entiers non signés de 8 et 32 bits. Chaque valeur commence par un octet de type immédiatement suivi des données correspondantes.

| Type | Valeur Lua | Données |
| ---: | --- | --- |
| 0 | `nil` | Aucune |
| 1 | `false` | Aucune |
| 2 | `true` | Aucune |
| 3 | Entier | Entier signé de 64 bits |
| 4 | Flottant | Nombre fini au format IEEE 754 binary64 |
| 5 | Chaîne d’octets | Longueur en octets au format `u32`, puis exactement ce nombre d’octets, y compris les éventuels octets nuls |
| 6 | Table | Nombre d’entrées au format `u32`, puis chaque clé suivie de sa valeur, chacune précédée de son octet de type |

Une table peut être vide, comporter des indices discontinus ou mélanger des clés booléennes, numériques et textuelles. L’unicité des clés suit les règles d’égalité de Lua. L’entier `1` et le flottant `1.0` ne peuvent donc pas coexister comme clés. Omettez les entrées absentes. Une clé ou une valeur de table explicitement égale à `nil` est invalide. Les références répétées à une table acyclique donnent des copies indépendantes. Les cycles, les métatables, les tables comme clés, les fonctions, les threads, les userdata, les instances de classe et les conteneurs natifs ne sont pas pris en charge.

Une **liste de valeurs** commence par un compteur `u32`, puis contient autant de valeurs précédées de leur type. Les arguments et les résultats d’une RPC conservent chaque position `nil`, même en fin de liste. Par exemple, l’absence de résultat s’encode par `00 00 00 00`, et un unique `nil` par `01 00 00 00 00`.

Un message complet, en-têtes compris, est limité à **2 Mio**. Chaque valeur ou liste de valeurs entière accepte au maximum **65 536 nœuds** (tables, clés et valeurs comprises) et **64 niveaux** d’imbrication à partir de la profondeur zéro. Les types inconnus, les données tronquées, les octets excédentaires, les compteurs invalides et les nombres non finis sont rejetés.

L’[API HTTP de gestion](#santé-http-et-gestion-en-lecture-seule) représente une `WireValue` en JSON par `["nil"]`, `["bool",true]`, `["int","9223372036854775807"]`, `["float","1.5"]`, `["string","Ynl0ZXM="]` ou `["table",[[key,value],...]]`. Les données numériques sont du texte décimal et les chaînes d’octets utilisent Base64. Chaque paire d’une table contient deux valeurs étiquetées de manière récursive.

## Messages WebSocket

Pour [l’exemple de déploiement](<Déploiement et paramètres de l’éditeur.md#déployer-et-démarrer>), connectez-vous à `ws://host:7100/api/v1/net`. En connexion directe, utilisez le port du jeu de votre instance. Avec un proxy TLS, utilisez une adresse telle que `wss://game.example.com/api/v1/net`. Ne mettez jamais les identifiants dans les URL. La compression des messages WebSocket est désactivée.

Les **messages de contrôle** utilisent du texte JSON en UTF-8. Envoyez d’abord `{"type":"auth","key":"<project-key>"}` dans les 10 secondes, sans dépasser 32 Kio. Seul le [serveur local de l’éditeur](<Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) accepte une clé vide. Une authentification absente ou invalide ferme la connexion avec le code `4401` et arrête la reconnexion automatique pour cette session de jeu. Attendez `{"type":"ready","version":1}` avant d’envoyer des messages applicatifs. L’admission au projet ne lie pas automatiquement de compte joueur.

Chaque **message applicatif** occupe un message WebSocket binaire. Le premier octet est le code d’opération. Ajoutez les champs dans l’ordre indiqué, sans octets de remplissage ni longueur globale. Les valeurs et les listes utilisent l’[encodage binaire décrit ci-dessus](#données-lua-et-encodage-réseau). Une requête applicative au format texte ferme la connexion avec le code `1003`.

| Code | Sens | Opération | Champs suivant le code |
| ---: | --- | --- | --- |
| 1 | Client → serveur | Instantané | ID, module, une valeur de paramètre |
| 2 | Client → serveur | `CallAsync` | ID, module, nom de la RPC, liste d’arguments |
| 3 | Client → serveur | `Send` | Module, nom du gestionnaire à sens unique, liste d’arguments |
| 4 | Serveur → client | Succès de l’instantané | ID, une valeur de type table |
| 5 | Serveur → client | Succès de la RPC | ID, liste de résultats |
| 6 | Serveur → client | Échec de l’instantané ou de la RPC | ID, code d’erreur, message d’erreur, délai avant une nouvelle tentative |
| 7 | Serveur → client | Événement | Module, nom de l’événement, liste d’arguments |

L’ID, le module, les noms de gestionnaire et d’événement ainsi que le code d’erreur s’encodent chacun avec une longueur en octets au format `u8` suivie des octets ASCII. Les ID et les noms contiennent de 1 à 128 lettres, chiffres, points, traits de soulignement ou traits d’union. Un code d’erreur comporte de 1 à 64 caractères alphanumériques et commence par une lettre. Le message d’erreur contient une longueur en octets au format `u32` suivie d’au plus 16 Kio de texte UTF-8. Le délai avant une nouvelle tentative est un nombre entier de secondes au format `u32`. Zéro signifie qu’aucun délai n’a été fourni.

Si un message d’erreur dépasse cette limite, le serveur envoie le plus long préfixe possible sans couper de caractère UTF-8 ; la longueur ne compte que les octets du message. Le client natif rejette les messages trop longs et les séquences UTF-8 invalides.

Associez chaque réponse à une requête en attente par son ID. Un ID déjà en attente ou un en-tête de requête mal formé ferme la connexion avec le code `1008`. Les résultats d’une RPC réussie précèdent les événements mis en file par cet appel. `Send` n’a pas d’ID et ne produit aucune réponse, même en cas de refus. Un gestionnaire à sens unique peut néanmoins émettre des événements en cas de succès.

- Chaque connexion accepte jusqu’à 256 requêtes en attente pour un total de 8 Mio, messages à sens unique inclus. Son tampon de sortie est limité à 8 Mio. Le serveur ferme les connexions lentes et utilise les trames ping/pong pour détecter les connexions interrompues. Les [limites du projet et des gestionnaires](<Déploiement et paramètres de l’éditeur.md#configurer-les-limites-du-serveur>) sont configurables.
- Chaque multidiffusion ou publication sur un canal compte pour un événement. Par VM, les livraisons en attente sont limitées à 65 536 destinataires tous événements confondus et à 64 Mio une fois les copies destinées à chaque session comptabilisées. Lors d’une même validation, l’hôte peut examiner au plus 262 144 destinataires avant élimination des doublons. Le dépassement de l’une de ces limites de livraison fait échouer l’appel avec `RateLimited`.

Le serveur envoie `reset` dans un message de contrôle indépendant. Une réinitialisation du projet contient une liste de modules vide. Celle d’une VM enfant précise `"scope":"child"` et énumère les modules acheminés vers cette VM. Avant de reprendre les requêtes concernées, renvoyez le jeton opaque dans un message texte `reset_ack` d’au plus 1 Kio. Le serveur ferme la connexion s’il ne reçoit pas l’accusé de réception correspondant dans les 10 secondes. Le [client natif s’en charge automatiquement](<API client native.md#gérer-une-réinitialisation-du-serveur>).

```text
serveur → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → serveur  {"type":"reset_ack","token":"<uuid>"}
```

## Santé HTTP et gestion en lecture seule

Dans le même exemple, l’URL de base de l’API HTTP est `http://host:7100/api/v1`. La route publique `GET /api/v1/health` ne nécessite aucune clé et renvoie `{"service":"LudorkServer","project":"MyGame"}`. Le champ `project` identifie le projet desservi par cette instance.

Les requêtes et les écritures de données utilisent les API de modules WebSocket ; il n’existe aucun point d’accès REST de compte ou de champ ni de jeton d’écriture.

Dans les services déployés, `GET /health` autorise les requêtes cross-origin du navigateur via `Access-Control-Allow-Origin: *` (les clients navigateur omettent les identifiants) ; le mode local omet CORS et restreint les requêtes navigateur au service local. Cette permission cross-origin ne s’applique qu’à la route publique de santé.

Ouvrez le site de gestion à la racine de son propre port, par exemple `http://host:7101/`. Le site relaie les appels de même origine sous `/api/v1/admin` vers le port du jeu configuré. Le backend impose l’authentification et n’active pas CORS pour la gestion.

En lancement local, envoyez `{"key":"","password":""}` avec l’en-tête `X-Ludork-Admin: 1` et conservez le cookie de session ; un service déployé exige deux identifiants non vides.

| Méthode et chemin sous `/api/v1/admin` | Exigence | Corps en cas de succès |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` et `X-Ludork-Admin: 1` | `{"project":"MyGame"}`, plus un cookie de session. |
| `GET /session` | Cookie de session | `{"project":"MyGame"}` |
| `POST /logout` | Cookie de session et `X-Ludork-Admin: 1` | `{}`, efface le cookie. |
| `GET /status` | Cookie de session | Vue d’ensemble de l’exécution du projet (`project`, `localMode`, `uptimeSeconds`, `lua`, `network`, `policy` et résumé `storage`). L’objet `policy` indique `gamePort`, `managementPort` et `trustedProxyCount`. |
| `GET /accounts` | Cookie de session, paramètres facultatifs `category` et `order=desc` | `{accounts:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories` | Cookie de session | `{categories:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories/:category` | Cookie de session, nom exact du champ `field` facultatif | `{value:WireValue, sizeBytes:number, updatedAt:string, fieldCount:number, nextCursor:string\|null}`. La table couvre une page. La taille, l’horodatage et le nombre de champs décrivent toute la catégorie. |
| `GET /search` | Cookie de session et paramètres facultatifs `q`, `account`, `category`, `field`, `type` et `limit` (1–200, 50 par défaut) | Chaque correspondance précise le champ de premier niveau et le chemin imbriqué. Le résultat inclut `matches`, `scannedAccounts`, `scannedFiles`, `skippedFiles` et `truncated`. Les compteurs de fichiers correspondent aux catégories logiques. La recherche couvre au plus 500 catégories, 8192 champs, 16 Mio de valeurs encodées et 1,5 seconde. |

Les trois routes de consultation des comptes acceptent un curseur exclusif facultatif `after`, une sous-chaîne de nom `q` insensible à la casse et une limite `limit` (1–100, 50 par défaut). Les résultats suivent l’ordre croissant des octets UTF-8, sauf si l’ordre décroissant des comptes est demandé. Omettez le curseur au départ, puis poursuivez avec `nextCursor` jusqu’à ce qu’il vaille `null`. Les valeurs volumineuses peuvent raccourcir une page. L’inspecteur filtre, copie et télécharge les champs de la page affichée. Utilisez **Global Query** pour effectuer une recherche sur plusieurs pages.

Encodez chaque paramètre de chemin comme un seul segment d’URL. Les sessions sont liées au projet et expirent au bout de huit heures. La déconnexion et le redémarrage du backend les invalident. Le nom du cookie dépend du nom du projet et du port d’administration. Les cookies sont `HttpOnly`, `SameSite=Strict` et limités au chemin `/api/v1/admin`.

Les réponses définissent `Cache-Control: no-store`, et le frontend ne stocke jamais d’identifiants dans le stockage du navigateur (uniquement des préférences d’interface non sensibles comme le thème). Il n’existe aucune API de gestion d’écriture ou de suppression ; la visionneuse affiche les entiers exacts, les clés typées et les chaînes d’octets échappées.

Les réponses HTTP non 2xx incluent `code`, `message` et `retryAfterSeconds` facultatif. Les statuts courants sont `400` (`InvalidArgument`), `401`/`403` (`AuthenticationFailed`), `404` (`InvalidArgument` pour les ressources manquantes), `429` (`RateLimited`, qui définit aussi `Retry-After`) et `500` (`StorageFailure` ou `ServerFailure`). Les échecs de requêtes d’instantané et de RPC utilisent des trames d’erreur binaires.

Le trafic direct HTTP et WS circule en clair. La clé de projet seule ne confère aucune identité de joueur. Consultez les [limites de confiance du déploiement](<Déploiement et paramètres de l’éditeur.md#gestion-et-limites-opérationnelles>) avant d’exposer le service.
