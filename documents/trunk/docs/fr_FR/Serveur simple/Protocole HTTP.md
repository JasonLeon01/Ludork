# Lua serveur et protocole

Node.js gère les connexions, l’authentification des projets, le stockage et la supervision des processus, tandis que les modules Lua 5.4.5 du projet implémentent des instantanés explicites, des RPC sans valeur de retour et des événements nommés. Chaque projet s’exécute dans un processus Wasmoon isolé, sans les extensions Standard du client ni modules natifs. Consultez l’[API client native](<API client native.md>) pour l’utilisation des proxys côté client et [Entrée Lua du projet](<Déploiement et paramètres de l’éditeur.md#entrée-lua-du-projet>) pour les chemins d’entrée.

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
- **RPC (`Rpc.FunctionName(context, ...)`) :** Reçoit des arguments Lua purs positionnels, y compris les trous `nil` et les valeurs `nil` finales, et ignore les valeurs de retour. Les appels d’une même connexion s’exécutent dans l’ordre d’envoi, et chaque projet exécute ses gestionnaires en série. Les appels de stockage de l’hôte suspendent la coroutine actuelle jusqu’à ce que Node.js ait terminé, ce qui permet d’écrire du Lua séquentiel. Ne conservez pas `context` et n’appelez pas ses services après le retour d’un gestionnaire.

| Membre du contexte | Signification |
| --- | --- |
| `ProjectName`, `ModuleName` | Projet actuel et module enregistré. |
| `SessionId` | ID opaque de la connexion en ligne actuelle. |
| `PeerAddress` | Adresse TCP réelle du pair ; les en-têtes transférés sont ignorés. |
| `Storage` | Services de stockage confinés à ce projet. |
| `Notify(event, ...)` | Met en file d’attente un événement pour l’appelant. |
| `Send(sessionId, event, ...)` | Met en file d’attente un événement pour une connexion en ligne de ce projet. |
| `Broadcast(event, ...)` | Met en file d’attente un événement pour toutes les connexions en ligne de ce projet. |
| `AdmitWrite(account, category, field)` | Applique l’intervalle configuré uniquement dans la RPC `Storage.WriteField` fournie. |

Appelez les méthodes du contexte avec `:`. Les événements portent le nom du module actuel et sont envoyés après la réussite du gestionnaire ; un gestionnaire en échec abandonne ses événements en file d’attente sans annuler les écritures de stockage déjà effectuées. Les destinataires déconnectés ne reçoivent aucun rattrapage, et les événements n’actualisent jamais les données des proxys clients.

Une erreur Lua ordinaire fait échouer la requête avec `ServerFailure`. Les gestionnaires peuvent plutôt lever une table avec `code` (chaîne), `message` (chaîne) et `retryAfterSeconds` (entier positif facultatif) ; les codes doivent commencer par une lettre ASCII suivie d’au plus 63 lettres ou chiffres ASCII (les codes invalides correspondent à `ServerFailure`), tandis que les erreurs de l’hôte conservent leurs codes stables.

La validation et l’autorisation des comptes relèvent du projet, car la clé de projet partagée n’authentifie pas les ID de compte individuels.

- **Limites d’exécution :** Chaque projet dispose d’une limite d’allocateur Lua de 64 Mio, d’un budget d’interruption d’exécution Lua de 9 secondes et d’une échéance globale d’invocation de 10 secondes, temps en file d’attente inclus.
- **Récupération et isolation :** Un plantage, un dépassement de délai d’une invocation active ou un échec mémoire invalide les connexions de ce projet et redémarre son état Lua. Les appels en attente précédents échouent sans rejeu ; les nouvelles requêtes pendant la récupération attendent dans la file d’attente bornée dans le cadre de leurs échéances d’origine, tandis que les autres projets, les vérifications de santé et la gestion restent disponibles. Une entrée qui ne se charge pas fait échouer les requêtes de ce projet jusqu’à correction et redémarrage.
- **Restrictions du bac à sable :** La logique serveur ne peut pas utiliser `io`, `os`, `debug`, `load`, `loadfile`, `dofile` ni le chargement de bibliothèques natives ; toute persistance passe par `context.Storage`.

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

- **Appels et données manquantes :** Appelez les méthodes de `context.Storage` avec `:`. Les lectures ne créent jamais de comptes ; les comptes ou catégories absents produisent des listes vides ou des résultats de champ manquant, tandis que les erreurs d’inspection du système de fichiers et de données corrompues lèvent `StorageFailure`.
- **Liste des comptes (`ListAccounts`) :** `sampleCount` accepte des entiers signés 64 bits non négatifs (`nil` ou `0` retourne tous les comptes correspondants dans l’ordre croissant des octets UTF-8 ; un nombre positif échantillonne des comptes distincts dans un ordre aléatoire, plafonné au nombre de comptes éligibles). `categoryFilter` vérifie la présence d’un fichier `.ldata` régulier sans valider son contenu. Il n’y a pas de curseur : réduisez `sampleCount` si la réponse dépasse la limite de message.
- **Ordre des champs et curseurs (`ListFields`) :** Les champs sont triés dans l’ordre décroissant des octets UTF-8, indépendamment de la locale ou de l’interprétation numérique. `beforeKey = nil` commence la première page ; une clé fournie est une borne supérieure exclusive, qu’elle soit stockée ou non. `limit` vaut `50` par défaut (plage `1–100`). `nextCursor` est la dernière clé retournée quand d’autres champs suivent, ou `nil` sinon (les plages vides retournent des `entries` vides et `nextCursor = nil`).
- **Pagination en direct (`ListFields`) :** La pagination lit les fichiers en direct, sans instantané partagé entre requêtes. Actualisez depuis la première page pour voir les nouvelles clés au-dessus d’un curseur, et utilisez des horodatages de largeur fixe lorsque l’ordre des octets doit représenter le temps.
- **Écritures et atomicité (`WriteField`) :** Les écritures créent le compte et la catégorie au besoin ; écrire `nil` supprime le champ tout en conservant le fichier de catégorie et le répertoire du compte. Les mises à jour d’un même fichier sont sérialisées et validées atomiquement via un fichier temporaire, tandis que des fichiers distincts se mettent à jour indépendamment.
- **Limites de taille de fichier et de transaction :** Chaque fichier de catégorie complet est limité à **1 Mio**, encodage et saut de ligne final inclus. Il n’existe ni transactions entre fichiers, ni sauvegardes automatiques, ni annulation des écritures antérieures si une instruction ultérieure échoue, et un dépassement de délai ou une perte de réponse peut survenir après la validation d’une écriture.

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

- **Plafonds de file d’attente et de tampon :** Le travail entrant est plafonné à 256 appels et 8 Mio par connexion et par projet ; la mise en tampon sortante est plafonnée à 8 Mio par connexion (les connexions lentes sont fermées).
- **Plafonds d’événements et maintien de connexion :** Un gestionnaire peut mettre en file d’attente au plus 256 événements et 8 Mio de messages d’événement encodés. Les trames ping/pong détectent et suppriment les connexions mortes. Consultez [Appeler des RPC et recevoir des événements](<API client native.md#appeler-des-rpc-et-recevoir-des-événements>) pour les règles de délai d’attente, d’annulation et de récupération côté client.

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
