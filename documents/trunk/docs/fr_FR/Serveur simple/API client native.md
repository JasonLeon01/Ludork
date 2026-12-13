# API client native

Configurez le lancement local ou l’URL et la clé du client empaqueté dans [Déploiement et paramètres de l’éditeur](<Déploiement et paramètres de l’éditeur.md>). `Global.Net` permet d’obtenir des instantanés, d’appeler des RPC asynchrones, d’envoyer des messages à sens unique et de recevoir des événements nommés. Le C++ gère la connexion WebSocket, le codage binaire et la remise sur le thread logique. La clé de projet autorise la connexion. Le jeu doit authentifier le joueur via un module du projet avant d’accéder aux fonctions protégées. `GlobalCore.Server.CheckConnectionAsync` effectue un contrôle HTTP ou HTTPS indépendant.

## Intégration serveur désactivée

Avant d’afficher des fonctionnalités en ligne, appelez `Net.IsEnabled()` (via `require("Global.Net")`) : la fonction renvoie `true` lorsque le build en cours inclut l’intégration serveur et `false` sinon. La fonction native `GlobalCore.NetTransport.IsEnabled()` effectue la même vérification locale. Aucune des deux n’ouvre de connexion, ne journalise de diagnostic ni ne vérifie la disponibilité du serveur.

Lorsque l’intégration serveur est désactivée dans le build, chaque opération réseau du tableau ci-dessous affiche un diagnostic et retourne immédiatement, sans se connecter, envoyer ni mettre en file d’attente des requêtes, créer une opération asynchrone, enregistrer des écouteurs ni effectuer de scrutation, copier les paramètres de requête, modifier l’état des proxys, invoquer des callbacks ni publier d’événements d’erreur. Les API restent appelables avec ces valeurs de retour :

| Appel | Valeur de retour si désactivé |
| --- | --- |
| `module.CallAsync`, `Net.GetProxy`, `proxy:Sync`, `Server.CheckConnectionAsync`, `NetTransport.GetSnapshotAsync`, `NetTransport.CallAsync` natif | `nil` |
| `module.Subscribe`, `module.SubscribeError`, `Net.SubscribeReady`, `Net.SubscribeReset` | `0`, sans écouteur |
| `module.Unsubscribe`, `Net.UnsubscribeReady`, `Net.UnsubscribeReset` | `false` |
| `module.Send` | Aucune valeur |

Vérifiez qu’une opération n’est pas `nil` avant de l’attendre ou d’appeler ses méthodes. Un appel désactivé ne produit ni résultat d’échec `Disabled` ni résultat de santé `Disconnected`. `Net.DefineModule`, la construction d’un proxy à partir de données locales, `proxy:GetValue`, `proxy:SetValue`, `proxy:ReplaceSnapshot` et `NetTransport.CloneValue` natif fonctionnent comme des opérations locales. Le comportement des requêtes, des callbacks et de la connexion décrit ci-dessous s’applique lorsque l’intégration est activée.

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

`Net.DefineModule(name, proxyClass?)` renvoie le module utilisé pour les RPC, les messages et les abonnements. Omettez la classe pour un module uniquement destiné aux RPC ou pour utiliser directement `Global.NetProxy`. Toute classe explicite doit en dériver. Les doublons sont refusés. L’enregistrement n’ouvre aucune connexion. Chargez la définition avec `require` avant de demander un proxy.

Une sous-classe qui surcharge `init(moduleName, params, snapshot)` doit appeler l’initialiseur de base avec ces arguments ; sinon, l’initialiseur hérité s’exécute. Consultez [Classes Ludork](<../Premiers pas/Ludork Lua avancé.md#classes-ludork>) pour la construction des classes et les déclarations miroir.

Les noms de modules, de RPC et d’événements sont sensibles à la casse ; leur jeu de caractères et leur limite de longueur sont définis dans [Modules Lua du serveur](<Protocole HTTP.md#modules-lua-du-serveur>). Les noms de fonctions RPC désignent la table `Rpc` du module serveur, pas les noms des accesseurs du proxy.

Les fonctions publiques de Net, du proxy, les accesseurs et les fonctions RPC utilisent le PascalCase (`GetProxy`, `Sync`, `GetName`, `SetName`), tandis que le constructeur de classe utilise `init`.

## Récupérer et actualiser des instantanés

```lua
local Net = require("Global.Net")
local Profile = require("Source.Net.Profile")
local Logging = require("Global.Utils.Logging")

local operation = Net.GetProxy("Profile", nil, function(result)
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

local errorToken = Profile.SubscribeError(function(failure)
    Logging.warning("Profile transport failed (%s)", failure.code)
end)

local eventToken = Profile.Subscribe("NameChanged", function(revision, name)
    Logging.info("Profile %d: %s", revision, name)
end)

Profile.Send("Typing", false)
local operation = Profile.CallAsync("SetName", function(result)
    if result.ok then
        local values = assert(result.values)
        Logging.info("Saved %s at revision %d", values[1], values[2])
    else
        Logging.warning("SetName failed (%s)", result.code)
    end
end, "Ada")
```

Appelez les fonctions de la table serveur `Rpc` avec `module.CallAsync(name, callback, ...)`. Cette méthode renvoie une `Engine.AsyncOperation`. Passez `nil` à la place du callback pour utiliser uniquement l’opération. Une fois celle-ci terminée, `operation:getResult()` renvoie la même table que celle transmise au callback. Elle contient `ok`, `code`, `message`, `requestId`, éventuellement `retryAfterSeconds` et, en cas de succès seulement, `values`. Utilisez `table.unpack(values, 1, values.n)` pour préserver toutes les positions, y compris les `nil` finaux. En l’absence de résultat, `values.n == 0`. Les délais et les règles d’annulation des instantanés s’appliquent aussi aux RPC.

`module.Send(name, ...)` appelle uniquement une fonction de la table serveur `Send`. Cette méthode ne renvoie rien, ne crée aucune opération et ne reçoit aucune trame d’acquittement ou d’erreur. Utilisez une RPC si le résultat importe. Les deux méthodes conservent la position de chaque argument, y compris les `nil`, et transmettent une table comme argument unique.

`module.Subscribe(eventName, handler)` et `module.SubscribeError(handler)` retournent des jetons d’écouteur entiers, et `module.Unsubscribe(token)` indique s’il a supprimé un écouteur de ce module. Abonnez-vous avant d’émettre une RPC dont l’événement vous importe. Les écouteurs restent actifs jusqu’au désabonnement ou à la fin de la session de jeu, et persistent à travers la récupération de connexion ; désabonnez-les lorsque l’écran ou l’objet qui les possède n’en a plus besoin :

```lua
Profile.Unsubscribe(eventToken)
Profile.Unsubscribe(errorToken)
```

Les événements arrivent sur le thread logique avec leurs arguments positionnels. Aucun historique n’est conservé pour les clients déconnectés.

Les abonnements aux événements, erreurs, ouvertures de connexion et réinitialisations utilisent `EventBus`. Si un écouteur lève une erreur, le moteur la journalise puis appelle les autres. Les erreurs des callbacks de fin remontent à l’hôte après l’enregistrement du résultat.

Les abonnés aux erreurs reçoivent les erreurs de connexion et les échecs locaux d’envoi de messages à sens unique. La table comprend `code`, `message`, `module` et, le cas échéant, `functionName`, `requestId` et `retryAfterSeconds`. Les échecs des instantanés et des RPC figurent dans le résultat de leur opération. Les arguments incorrects ou les valeurs non prises en charge provoquent une erreur de programmation lors de l’appel.

Les modules partagent une connexion par session de jeu. Le premier instantané, appel RPC, message ou abonnement l’ouvre. `Net.SubscribeReady(handler)` renvoie un jeton entier. La fonction est appelée sans argument après chaque négociation réussie, y compris à la reconnexion. Abonnez-vous avant d’ouvrir la connexion pour y authentifier le joueur, puis attendez la réussite de l’authentification avant d’émettre des requêtes protégées. `Net.UnsubscribeReady(token)` supprime l’écouteur et indique s’il était présent.

Une déconnexion supprime l’association au compte et fait échouer les opérations en attente, sans les rejouer. Le client se reconnecte après un délai aléatoire plafonné initialement à une seconde. Ce plafond double à chaque échec, jusqu’à 30 secondes. Une connexion stable pendant 30 secondes rétablit le plafond initial. Si la clé du projet est refusée, le client cesse de se reconnecter pour la session. Corrigez les paramètres de compilation et relancez le jeu.

La file des requêtes en attente et celle des notifications entrantes du client sont chacune limitées à 256 entrées et à 8 Mio. Si la première est pleine, le nouvel appel échoue avec `QueueFull`. Si la seconde déborde, le client signale `QueueFull`, ferme la connexion puis se reconnecte.

> **Une RPC peut avoir déjà validé une écriture au moment d’un dépassement de délai, d’une déconnexion ou d’une réinitialisation.** Récupérez un nouvel instantané avant de décider de réessayer une action. Le serveur n’annule pas automatiquement les écritures et ne garantit pas une exécution unique en cas de nouvel envoi.

### Appliquer les changements en Lua

`proxy:SetValue(key, value)` copie un champ dans l’instantané local. Passez `nil` pour le supprimer. `proxy:ReplaceSnapshot(snapshot)` valide et copie toute la table. Ces opérations n’envoient aucune requête et ne modifient aucun autre proxy.

Dans cet exemple, le profil ne contient que deux champs, dont `revision` défini par le jeu. Les événements consécutifs modifient directement le proxy. Un trou dans la séquence déclenche un seul `Sync`, partagé par les trous suivants. Puisque `Sync` remplace l’instantané avant d’appeler le callback de fin, conservez une copie du dernier état appliqué pour le restaurer si une réponse plus ancienne arrive.

```lua
local Profile = require("Source.Net.Profile")

local function watchProfile(proxy)
    local applied = {revision = proxy:GetValue("revision"), name = proxy:GetValue("name")}
    local syncing = false
    local wanted = applied.revision

    local function refresh()
        if syncing then return end
        syncing = true
        local requested = wanted
        proxy:Sync(function(result)
            syncing = false
            if not result.ok then return end
            local revision = proxy:GetValue("revision")
            if revision < applied.revision then
                proxy:ReplaceSnapshot(applied)
            else
                applied = {revision = revision, name = proxy:GetValue("name")}
            end
            if wanted > requested and wanted > applied.revision then
                refresh()
            end
        end)
    end

    return Profile.Subscribe("NameChanged", function(revision, name)
        if revision <= applied.revision then return end
        wanted = math.max(wanted, revision)
        if revision == applied.revision + 1 then
            applied = {revision = revision, name = name}
            proxy:SetValue("name", name)
            proxy:SetValue("revision", revision)
        else
            refresh()
        end
    end)
end
```

Appelez `watchProfile(proxy)` après le premier chargement et désabonnez le jeton renvoyé en quittant l’écran. Le jeu peut relancer l’actualisation en cas d’échec ou si la révision reçue est encore trop ancienne. Le framework ne conserve aucun historique de révisions.

### Gérer une réinitialisation du serveur

Après une défaillance de VM, l’hôte conserve la connexion et le compte associé. Le client natif acquitte automatiquement la [réinitialisation](<Protocole HTTP.md#messages-websocket>), même sans écouteur. La même connexion ne déclenche pas un nouvel appel de disponibilité. Si Node.js s’arrête, le client suit la procédure normale de reconnexion.

`Net.SubscribeReset(handler)` renvoie un jeton d’écouteur entier. Le gestionnaire s’exécute sur le thread logique et reçoit une table contenant deux champs, `scope` et `modules`.

- Si `scope == "project"`, la VM principale a redémarré. Tous les modules sont concernés et `modules` est un tableau vide.
- Si `scope == "child"`, `modules` contient les noms des modules que la VM enfant perdue gérait pour cette session. Les requêtes destinées aux autres modules se poursuivent.

Avant d’appeler les écouteurs de réinitialisation, le client fait échouer les requêtes concernées, en attente ou en cours, avec le code `ServerFailure`. Les abonnements restent actifs et les proxys conservent leur dernier instantané. Le client ne rejoue aucun appel. Dans le gestionnaire, rejoignez les canaux, récupérez de nouveaux instantanés et restaurez les écrans concernés. `Net.UnsubscribeReset(token)` indique si un écouteur de réinitialisation a été supprimé.

## Valeurs Lua et erreurs

Les paramètres et les données d’instantané acceptent les valeurs Lua ordinaires : `nil`, booléens, nombres finis, chaînes d’octets et tables acycliques. Les clés mixtes et clairsemées booléennes/numériques/de chaîne et les entiers signés 64 bits sont préservés ; les fonctions, threads, userdata, objets de classe ou natifs, métatables, cycles et clés de table sont rejetés. Consultez [Données Lua et encodage réseau](<Protocole HTTP.md#données-lua-et-encodage-réseau>) pour les règles exactes de valeurs et de taille (ces valeurs n’utilisent pas le contrat de conversion JSON `RuntimeData`).

Les résultats réseau utilisent des **codes de chaîne**, notamment `InvalidArgument`, `AuthenticationFailed`, `Timeout`, `ConnectionFailed`, `InvalidResponse`, `QueueFull`, `StorageFailure`, `ServerFailure` et `RateLimited`, plus tout code serveur personnalisé valide. Branchez-vous sur `code` et journalisez `message` pour le diagnostic ; lorsque `retryAfterSeconds` est présent, attendez au moins ce nombre de secondes entières avant de réessayer.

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
