# API client native

Configurez le lancement local ou l’URL du serveur et la clé de projet du client empaqueté via [Déploiement et paramètres de l’éditeur](<Déploiement et paramètres de l’éditeur.md>). Le code de jeu utilise `Global.Net` pour les instantanés de données explicites, les RPC sans valeur de retour et les événements serveur nommés, tandis que le C++ gère la connexion WebSocket, l’encodage réseau et la livraison sur le thread logique, si bien que Lua ne fournit jamais d’identifiants. `GlobalCore.Server.CheckConnectionAsync` fournit une sonde de santé HTTP distincte.

## Intégration serveur désactivée

Lorsque l’intégration serveur est désactivée dans le build, chaque appel serveur affiche un diagnostic et retourne immédiatement, sans se connecter, envoyer ni mettre en file d’attente des requêtes, créer une opération asynchrone, enregistrer des écouteurs ni effectuer de scrutation, copier les paramètres de requête, modifier l’état des proxys, invoquer des callbacks ni publier d’événements d’erreur. Les API restent appelables avec ces valeurs de retour :

| Appel | Valeur de retour si désactivé |
| --- | --- |
| `Net.GetProxy`, `proxy:Sync`, `Server.CheckConnectionAsync`, `NetTransport.GetSnapshotAsync` natif | `nil` |
| `module.Subscribe`, `module.SubscribeError`, `Net.SubscribeReset` | `0`, sans écouteur |
| `module.Unsubscribe`, `Net.UnsubscribeReset` | `false` |
| `module.CallRpcFunction` | Aucune valeur |

Vérifiez qu’une opération n’est pas `nil` avant de l’attendre ou d’appeler ses méthodes. Un appel désactivé ne produit ni résultat d’échec `Disabled` ni résultat de santé `Disconnected`. `Net.DefineModule`, la construction d’un proxy à partir de données locales, `proxy:GetValue` et `NetTransport.CloneValue` natif fonctionnent comme des opérations locales. Le comportement des requêtes, des callbacks et de la connexion décrit ci-dessous s’applique lorsque l’intégration est activée.

## Définir un module réseau et un proxy

Un proxy est un objet Lua local qui détient un instantané du serveur ; ses accesseurs lisent cet instantané sans E/S réseau. Définissez une sous-classe de `Global.NetProxy` dans son propre module, puis enregistrez-la sous le même nom de module réseau que sur le serveur (consultez [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>)).

```lua
-- Scripts/Source/Net/ProfileProxy.lua
local NetProxy = require("Global.NetProxy")

local ProfileProxy = {}

function ProfileProxy:GetName()
    return self:GetValue("name")
end

return class(ProfileProxy, NetProxy)
```

```lua
-- Scripts/Source/Net/Profile.lua
local Net = require("Global.Net")
local ProfileProxy = require("Source.Net.ProfileProxy")

return Net.DefineModule("Profile", ProfileProxy)
```

`Net.DefineModule(name, proxyClass)` retourne le handle de module utilisé pour les RPC et les abonnements. `proxyClass` doit dériver de `Global.NetProxy`, et les noms en double sont rejetés. Définir un module ne connecte pas ; exigez sa définition avant de demander un proxy.

Une sous-classe qui surcharge `init(moduleName, params, snapshot)` doit appeler l’initialiseur de base avec ces arguments ; sinon, l’initialiseur hérité s’exécute. Consultez [Classes Ludork](<../Premiers pas/Ludork Lua avancé.md#classes-ludork>) pour la construction des classes et les déclarations miroir.

Les noms de modules, de RPC et d’événements sont sensibles à la casse ; leur jeu de caractères et leur limite de longueur sont définis dans [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>). Les noms de fonctions RPC désignent la table `Rpc` du module serveur, pas les noms des accesseurs du proxy.

Les fonctions publiques de Net, du proxy, les accesseurs et les fonctions RPC utilisent le PascalCase (`GetProxy`, `Sync`, `GetName`, `SetName`), tandis que le constructeur de classe utilise `init`.

## Récupérer et actualiser des instantanés

```lua
local Net = require("Global.Net")
local Profile = require("Source.Net.Profile")
local Logging = require("Global.Utils.Logging")

local operation = Net.GetProxy("Profile", {account = "player-1"}, function(result)
    if not result.ok then
        Logging.warning("Profile failed: %s", result.message)
        return
    end
    local proxy = assert(result.proxy)
    Logging.info("Name: %s", tostring(proxy:GetValue("name")))
    proxy:Sync(function(refreshed)
        if refreshed.ok then
            assert(refreshed.proxy == proxy)
            Logging.info("Refreshed name: %s", tostring(proxy:GetValue("name")))
        end
    end)
end)
```

- **`Net.GetProxy(moduleName, params, callback)` :** Envoie toujours une nouvelle requête d’instantané et construit un nouveau proxy en cas de succès, même lorsque le nom et les paramètres correspondent à un appel antérieur. Les paramètres sont copiés au moment de la requête : les modifications ultérieures de la table de l’appelant n’affectent pas la requête ; les proxys et les instantanés distincts sont indépendants.
- **`proxy:Sync(callback)` :** Interroge le même module avec les paramètres capturés du proxy et actualise l’**objet existant**, en ne remplaçant son instantané complet qu’en cas de succès ; les synchronisations en attente, échouées ou annulées laissent l’instantané précédent lisible. Plusieurs synchronisations sur un même proxy sont sérialisées dans l’ordre d’appel (une requête par appel, jamais fusionnées). Appelez `GetProxy` pour interroger avec des paramètres différents.
- **`proxy:GetValue(key)` :** Retourne un champ de l’instantané ; les valeurs de table (y compris les tables imbriquées) sont retournées sous forme de copies indépendantes : modifier le résultat d’un accesseur ne peut donc pas altérer l’instantané ni le serveur. Les accesseurs métier comme `GetName` doivent utiliser `GetValue` plutôt que des champs privés. Ni les RPC ni les événements serveur n’actualisent automatiquement les proxys.

Lorsque l’intégration est activée, les deux méthodes de récupération exigent un callback et retournent `Engine.AsyncOperation`. Le callback reçoit une table de résultat Lua ordinaire :

| Champ | Signification |
| --- | --- |
| `ok` | Indique si un instantané a été obtenu et installé. |
| `code` | Code d’erreur sous forme de chaîne ; `"None"` en cas de succès. |
| `message` | Texte de diagnostic ; vide en cas de succès. |
| `proxy` | Le nouveau proxy pour `GetProxy`, ou le même objet pour une `Sync` réussie ; `nil` en cas d’échec. |
| `retryAfterSeconds` | Délai facultatif en secondes entières pour une requête limitée en fréquence. |

L’opération stocke ce résultat avant d’invoquer le callback : `operation:getResult()` retourne donc la **même table** que celle transmise au callback. Un échec se termine normalement avec `ok == false`. Une annulation explicite empêche la construction ou le remplacement du proxy et saute le callback, sans défaire le travail déjà accepté par le serveur. Fermer la session de jeu annule le travail en attente et supprime ses écouteurs.

Les requêtes ont une **échéance de 10 secondes à partir de la soumission**, temps de connexion et temps en file d’attente inclus ; les réponses traitées après cette échéance sont rejetées même si le thread logique était en pause à leur arrivée. Les wrappers `Global.Net` initialisent les mises à jour des opérations latentes, mais une boucle de mise à jour de jeu en cours d’exécution doit les pomper : les callbacks ne s’exécutent pas automatiquement dans un script nu (consultez [Mises à jour des opérations asynchrones](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#mises-à-jour-des-opérations-asynchrones>)).

## Appeler des RPC et recevoir des événements

```lua
local Profile = require("Source.Net.Profile")
local Logging = require("Global.Utils.Logging")

local errorToken = Profile.SubscribeError(function(error)
    Logging.warning("Profile RPC/connection failed (%s): %s", error.code, error.message)
end)

local eventToken = Profile.Subscribe("NameChanged", function(account)
    Logging.info("Name changed for %s", account)
    -- Faites un Fetch ou un Sync ici si cet écran a besoin d’un instantané plus récent.
end)

Profile.CallRpcFunction("SetName", "player-1", "Ada")
```

`module.CallRpcFunction(functionName, ...)` invoque la RPC serveur du même nom avec des arguments positionnels et ne retourne **aucune valeur ni aucun handle d’opération**. Un argument de table est transmis comme un seul argument, sans être déballé, et les trous `nil` ainsi que les arguments `nil` finaux conservent leurs positions. Les réponses métier arrivent sous forme d’événements nommés ; l’acquittement de réussite interne n’est pas retourné.

`module.Subscribe(eventName, handler)` et `module.SubscribeError(handler)` retournent des jetons d’écouteur entiers, et `module.Unsubscribe(token)` indique s’il a supprimé un écouteur de ce module. Abonnez-vous avant d’émettre une RPC dont l’événement vous importe. Les écouteurs restent actifs jusqu’au désabonnement ou à la fin de la session de jeu, et persistent à travers la récupération de connexion ; désabonnez-les lorsque l’écran ou l’objet qui les possède n’en a plus besoin :

```lua
Profile.Unsubscribe(eventToken)
Profile.Unsubscribe(errorToken)
```

Les événements livrent les arguments positionnels du serveur sur le thread logique et sont réservés aux clients en ligne ; les clients déconnectés ne reçoivent aucun rattrapage.

Les abonnements aux événements, aux erreurs et aux réinitialisations utilisent `EventBus`. Si un écouteur lève une erreur, le moteur la consigne et poursuit l’appel des autres écouteurs. Une erreur du callback de fin d’instantané remonte à l’hôte une fois le résultat enregistré dans l’opération. Les erreurs de l’application restent distinctes des erreurs de format des réponses réseau.

Une erreur de module contient `code`, `message`, `module`, ainsi que `functionName`, `requestId` et `retryAfterSeconds` facultatifs. Les échecs de RPC identifient la fonction et la requête lorsque c’est possible, tandis que les erreurs au niveau de la connexion peuvent les omettre. Les échecs d’instantané sont livrés via leurs callbacks de résultat. Les arguments locaux invalides, les valeurs non prises en charge et les callbacks manquants lèvent des erreurs de programmation à la frontière d’appel.

Tous les modules partagent une seule connexion par session de jeu, ouverte par la première récupération, RPC ou abonnement, afin que les clients uniquement abonnés puissent recevoir des événements. La perte de connexion fait échouer les requêtes en attente ; le transport se reconnecte automatiquement après les échecs ordinaires, sans rejouer les RPC, relancer les instantanés ni synchroniser les proxys existants. Un rejet d’authentification arrête la reconnexion pour cette session : corrigez la configuration compilée et démarrez une nouvelle session.

La file des requêtes en attente et celle des notifications entrantes du client sont chacune limitées à 256 entrées et à 8 Mio. Si la première est pleine, le nouvel appel échoue avec `QueueFull`. Si la seconde déborde, le client signale `QueueFull`, ferme la connexion puis se reconnecte.

> **Une RPC peut avoir déjà validé une écriture au moment d’un dépassement de délai, d’une déconnexion ou d’une réinitialisation.** Récupérez un nouvel instantané avant de décider de réessayer une action. Le serveur n’annule pas automatiquement les écritures et ne garantit pas une exécution unique en cas de nouvel envoi.

### Gérer une réinitialisation du serveur

Si le serveur perd une machine virtuelle Lua (VM), il peut conserver la connexion WebSocket et l’identifiant de session. Le transport natif accuse automatiquement réception du [message de réinitialisation](<Protocole HTTP.md#messages-websocket>), même en l’absence d’écouteur. Si le service Node.js s’arrête, la procédure habituelle de reconnexion s’applique.

`Net.SubscribeReset(handler)` renvoie un jeton d’écouteur entier. Le gestionnaire s’exécute sur le thread logique et reçoit une table contenant deux champs, `scope` et `modules`.

- Si `scope == "project"`, la VM principale a redémarré. Tous les modules sont concernés et `modules` est un tableau vide.
- Si `scope == "child"`, `modules` contient les noms des modules que la VM enfant perdue gérait pour cette session. Les requêtes destinées aux autres modules se poursuivent.

Avant d’appeler les écouteurs de réinitialisation, le client fait échouer les requêtes concernées, en attente ou en cours, avec le code `ServerFailure`. Les abonnements restent actifs et les proxys conservent leur dernier instantané. Le client ne rejoue aucun appel. Dans le gestionnaire, rejoignez les canaux, récupérez de nouveaux instantanés et restaurez les écrans concernés. `Net.UnsubscribeReset(token)` indique si un écouteur de réinitialisation a été supprimé.

## Valeurs Lua et erreurs

Les paramètres et les données d’instantané acceptent les valeurs Lua ordinaires : `nil`, booléens, nombres finis, chaînes d’octets et tables acycliques. Les clés mixtes et clairsemées booléennes/numériques/de chaîne et les entiers signés 64 bits sont préservés ; les fonctions, threads, userdata, objets de classe ou natifs, métatables, cycles et clés de table sont rejetés. Consultez [Données Lua et encodage réseau](<Protocole HTTP.md#données-lua-et-encodage-réseau>) pour les règles exactes de valeurs et de taille (ces valeurs n’utilisent pas le contrat de conversion JSON `RuntimeData`).

Les résultats réseau utilisent des **codes de chaîne**, notamment `InvalidArgument`, `AuthenticationFailed`, `Timeout`, `ConnectionFailed`, `InvalidResponse`, `QueueFull`, `StorageFailure`, `ServerFailure` et `RateLimited`, plus tout code serveur personnalisé valide. Branchez-vous sur `code` et journalisez `message` pour le diagnostic ; lorsque `retryAfterSeconds` est présent, attendez au moins ce nombre de secondes entières avant de réessayer.

## Module Storage fourni

Exigez `Global.Net.Storage` pour enregistrer le module client intégré et sa classe `Global.Net.StorageProxy` (l’entrée du serveur doit enregistrer `Modules.Storage` sous `"Storage"`). Récupérez les instantanés avec `Net.GetProxy("Storage", params, callback)` :

| `params.query` | Accesseurs du proxy |
| --- | --- |
| `"account_exists"` | `AccountExists()` |
| `"accounts"` | `GetAccounts()` |
| `"field"` | `IsFound()`, `GetFieldValue()` |
| `"fields"` | `GetEntries()`, `GetNextCursor()` |

Chaque accesseur ne lit que le résultat de requête de ce proxy ; les accesseurs sans rapport peuvent retourner `nil`. Les entrées exposent `key` et `value`, et un curseur suivant `nil` met fin à la pagination (transmettez un autre curseur dans une nouvelle requête `GetProxy`). Les paramètres de requête, l’échantillonnage des comptes, l’ordre des champs, les valeurs manquantes et les limites de stockage sont définis dans [Services de stockage](<Protocole HTTP.md#services-de-stockage>).

Écrivez avec `Storage.CallRpcFunction("WriteField", account, category, field, value)` (`nil` supprime le champ). Le succès émet `FieldWritten(account, category, field)` vers l’appelant. Cette RPC fournie est la seule à utiliser l’[intervalle d’écriture configuré](<Protocole HTTP.md#limites-de-fréquence-décriture>) (180 secondes par défaut) ; les RPC personnalisées n’en héritent pas, et il n’existe aucune API de jeton d’écriture.

## Qualité du réseau

Lorsque l’intégration est activée, `GlobalCore.Server.CheckConnectionAsync(callback)`, indépendant, exécute une sonde de santé HTTP de 3 secondes. Les points d’entrée personnalisés doivent initialiser `GlobalFunctions.NodeGraph.initLatent()` et pomper les mises à jour des opérations. Son callback reçoit `GlobalCore.ServerConnectionResult` ; resserrez la déclaration d’objet natif nullable générée avec `assert(result)` :

```lua
local GlobalCore = require("GlobalCore")
local Logging = require("Global.Utils.Logging")

GlobalCore.Server.CheckConnectionAsync(function(result)
    assert(result)
    if result.state == GlobalCore.ServerNetworkState.Normal then
        Logging.info("Normal: %s ms", tostring(result.roundTripMs))
    elseif result.state == GlobalCore.ServerNetworkState.Weak then
        Logging.info("Weak: %s ms", tostring(result.roundTripMs))
    else
        Logging.warning("Disconnected: %s", result.message)
    end
end)
```

`Normal` indique une réponse de santé valide du service configuré en moins de 300 ms, `Weak` indique plus de 300 ms mais moins de 3 secondes, et `Disconnected` indique l’absence de réponse valide ou une requête échouée. Le résultat expose aussi `ok`, `code` (`GlobalCore.ServerErrorCode`), `message` et `roundTripMs` lorsqu’une réponse valide arrive. Il retourne une `Engine.AsyncOperation` avec la sémantique standard d’identité callback/résultat et d’annulation.

Le point d’accès de santé ne vérifie pas la clé de projet : un résultat sain ne confirme donc ni l’authentification des RPC ni la connectivité Internet générale. Dans les clients natifs, la résolution DNS du système peut rester bloquée après une annulation et retarder la fermeture de la session ; l’annulation ne garantit pas d’échéance stricte pour le DNS ni pour la fermeture.
