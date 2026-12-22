# UI Avalonia, secrets et localisation

Ouvrez une fenêtre Avalonia appartenant à l’extension, stockez des identifiants dans le magasin de secrets de l’hôte et présentez des chaînes d’UI localisées dans la langue active de l’éditeur, sans dépendre des types internes de l’éditeur. Partez du [modèle Avec fenêtre](<Manifeste et extension minimale.md#modèle-généré>) qui référence `Ludork.Plugin.Avalonia` et les assemblies Avalonia partagés avec l’hôte, et inscrivez une commande de menu ou de menu contextuel de carte pour ouvrir votre fenêtre.

## Définir le propriétaire de la fenêtre

Convertissez `context.UserInterface` en `IAvaloniaPluginUserInterface` pour transmettre la fenêtre propriétaire de l’éditeur à `ShowDialog` :

```csharp
if (context.UserInterface is not IAvaloniaPluginUserInterface avaloniaUi)
{
    return PluginResult.Failed("Avalonia UI is unavailable.");
}

MyPluginWindow window = new();
await window.ShowDialog(avaloniaUi.Owner);
return PluginResult.Completed();
```

Définissez `WindowStartupLocation` à `CenterOwner` lorsque c’est pertinent. L’extension possède sa fenêtre, ses contrôles, l’état de sa vue, l’annulation et la libération des bitmaps ou autres ressources natives. Ne recherchez jamais une fenêtre de l’éditeur dans `Application.Current` et n’injectez pas de contrôles dans les vues appartenant à l’éditeur.

### Thème de l’hôte et utilitaires d’UI partagés

- **Ressources de thème (`Ludork.Plugin.Avalonia.PluginTheme`) :** lisez les couleurs sémantiques avec `Brush("Surface")` ou `Color("Accent")`, et accédez à la police d’UI (avec repli chinois) via `FontFamily`. Clés disponibles : `Background`, `Surface`, `Input`, `Hover`, `Border`, `Text`, `TextMuted`, `TextDisabled`, `Accent`, `AccentMuted`, `AccentHover`, `AccentPressed`, `TextOnAccent`, `Error`, `Warning` et `Success`. Ne lisez ces ressources qu’après l’initialisation de l’application de l’éditeur, et laissez les contrôles standard hériter du thème de l’hôte.
- **Normalisation de la teinte (`Ludork.Plugin.Avalonia.EditorBitmapEffects`) :** `NormalizeHue(double)` ramène les degrés dans `[0, 360)` et traite comme nulles les valeurs non finies ou les décalages à moins de `0.0001` degré d’un tour complet (`IsNeutralHue(double)` applique la même règle).
- **Décalage de teinte des bitmaps et du BGRA :** `CreateHueShiftedBitmap(Bitmap, double, CancellationToken)` retourne un nouveau bitmap aux taille et DPI du source, même pour un décalage neutre (la libération incombe à l’appelant). `ApplyHueShiftBgra(Span<byte>, int width, int height, int stride, double hue, CancellationToken)` modifie sur place un tampon BGRA non prémultiplié, en préservant l’alpha, les pixels entièrement transparents et le remplissage des lignes. Les deux acceptent un jeton d’annulation facultatif et utilisent la conversion HSV en double précision d’Avalonia avec arrondi RGB à l’entier le plus proche (comme le sélecteur de couleurs, qui conserve sa dernière teinte pour les couleurs en niveaux de gris).
- **Ancrage du zoom (`EditorZoomInput` / `EditorZoomAnchor`) :** `EditorZoomInput.PrimaryModifier` et `HasPrimaryModifier` correspondent à Command sur macOS et Control sur les autres plateformes. `EditorZoomAnchor.Capture(contentPoint, viewportPoint, origin, scale)` enregistre l’ancre du pointeur en coordonnées de contenu, et `Apply(scrollViewer, origin, scale)` la consomme après la mise en page en limitant le décalage au viewport (`scale` doit être positif et fini). La conversion des coordonnées, les abonnements à la mise en page et les réinitialisations du viewport incombent à l’appelant ; `IsPending` et `Clear()` exposent l’état en attente.
- Appelez `EditorZoomInput.BindReset(viewport, reset)` à la création du contrôle. Le raccourci `Ctrl/Command+0` exécute la dernière fonction enregistrée pour ce contrôle. Une fonction sans argument rétablit la vue par défaut. Pour maintenir le contenu visible au centre, utilisez `(contentPoint, viewportPoint) => …`. Les deux points indiquent le centre du contenu visible et le centre de la vue, chacun dans son propre repère. Le contrôle peut être un `ScrollViewer` ou son contenu. Sans conteneur de défilement, les deux points correspondent au centre du contrôle.
- **Analyse syntaxique Markdown (`MarkdownSyntax`) :** `GetLines`, `GetInlineMatches` et `ReadTable` partagent l’analyse sans charger de ressources ni ouvrir de liens. Passez `Profile.Documentation` pour les images de documentation, le barré et l’échappement des tableaux, ou `Profile.Assistant` pour les messages d’assistant et la préservation des échappements autres que les barres verticales. `ReadTable` retourne `null` si aucun tableau ne commence à cette ligne ; sinon `MarkdownTable` retourne `Header`, `Alignments`, des `Rows` complétées/tronquées et `ConsumedLines`. Les contrôles de rendu, le style, la validation des ressources et la gestion des liens restent à la charge de l’extension.

## Séparer les chemins du programme et des données

Traitez `PluginDirectory` (le contenu programme importé) comme en lecture seule et écrivez tous les paramètres, caches et historiques sous `PluginDataDirectory`. Les deux chemins reflètent la portée d’installation active de l’extension (données globales partagées ou données isolées par projet) ; ne dérivez jamais l’un ou l’autre chemin du répertoire de travail du processus.

- **Contrôle des chemins (`Ludork.Plugin.Abstractions.FileSystemPaths`) :** `PlatformComparer` et `PlatformComparison` utilisent une comparaison ordinale, insensible à la casse sous Windows. `TryGetRelativePath(root, path, out relative, comparison = null)` normalise les deux chemins séparément, retourne `true` avec `.` pour la racine ou le chemin relatif pour un descendant, et `false` avec une chaîne vide en dehors de la racine. La comparaison par défaut est `PlatformComparison`, et seules `Ordinal` et `OrdinalIgnoreCase` sont acceptées ; un chemin invalide peut lever une exception. Ce contrôle ne suit pas les liens et n’exige pas que les fichiers existent.
- **Noms réservés :** `FileSystemPaths.IsWindowsReservedDeviceName(name)` vérifie un nom de fichier ou de dossier sur toutes les plateformes selon les [règles des noms de périphériques Windows](<../Premiers pas/Modèles de projet.md#référence-des-modèles>) et lève `ArgumentNullException` si `name` vaut `null`.
- **Utilitaires de fichiers atomiques (`Ludork.Plugin.Abstractions.FilePersistence`) :** `WriteAllTextAtomic` et `WriteAllTextAtomicAsync` écrivent en UTF-8 sans BOM ; `WriteAtomic` et `WriteAtomicAsync` gèrent les formats à base de flux. Chacun écrit un fichier temporaire dans le même répertoire, force son écriture sur le stockage puis remplace la cible, avec nettoyage en cas d’échec. Les surcharges asynchrones vérifient l’annulation avant le remplacement, et le rappel synchrone `beforeCommit` s’exécute après la fermeture du fichier temporaire. La validation, les transactions multi-fichiers et les retours arrière restent à la charge de l’appelant.
- **Primitives de transaction personnalisées :** `CreateTemporaryPath(destination)` renvoie un chemin temporaire dans le même répertoire sans créer de fichier ; la méthode ignore le séparateur final et lève `ArgumentException` pour une racine du système de fichiers. `WriteDurable` crée un nouveau fichier et force son écriture sur le stockage. `MoveFile`, `DeleteFile` et `MoveDirectory` réessaient les échecs transitoires de partage ou d’accès sous Windows pendant 10 secondes au maximum, retirent l’attribut lecture seule de la destination avant écrasement ou suppression, et propagent les erreurs à l’appelant.
- **Renommage :** `FilePersistence.MoveDirectory(source, destination)` et `FilePersistence.MovePath(source, destination, caseOnly)` refusent d’écraser une destination existante. `MovePath` accepte un fichier ou un répertoire et ignore le séparateur final. Pour un renommage portant uniquement sur la casse, passez `true` afin de transiter par un nom temporaire dans le même répertoire (`ArgumentException` si `source` est une racine du système de fichiers) ; si le second déplacement échoue, l’utilitaire tente de rétablir le nom d’origine et propage l’erreur.
- **Ouverture de chemins (`Ludork.Plugin.Abstractions.SystemLauncher`) :** `Open(path, reveal = false)` ouvre un fichier ou un dossier avec l’application par défaut du système, ou le sélectionne dans l’Explorateur de fichiers ou le Finder lorsque `reveal` vaut `true` (en ouvrant le dossier parent sous Linux). Le séparateur final est ignoré, et une racine du système de fichiers s’ouvre directement même avec `reveal = true`. Sous Windows, un guillemet double dans le chemin lève `ArgumentException`. L’appel n’attend pas la fermeture de l’application et propage les erreurs de lancement.
- **Lots de fichiers parallèles (`Ludork.Plugin.Abstractions.FileBatch`) :** `Run` traite les entrées indépendantes avec au plus `min(inputs.Count, Environment.ProcessorCount)` workers par défaut, en retournant les résultats dans l’ordre des entrées et en respectant l’annulation. La surcharge avec état ajoute une limite facultative de workers (`maxWorkers`) ainsi que la création et la libération d’un état par worker.
- **Séquences aléatoires reproductibles (`Ludork.Plugin.Abstractions.StableRandom`) :** `StableRandom(uint seed)` reproduit la même séquence pour une même graine et un même ordre d’appels (la graine `0` est remplacée par `0xA341316C`). `Next(exclusiveMaximum)` renvoie un entier dans `[0, exclusiveMaximum)` pour une borne positive, et `NextInclusive(minimum, maximum)` inclut les deux bornes. Un intervalle vide ou contenant plus de `int.MaxValue` entiers lève `ArgumentOutOfRangeException` (sur `exclusiveMaximum` pour `Next` et sur `maximum` pour `NextInclusive`). `Shuffle<T>(IList<T> values)` mélange la liste sur place et lève `ArgumentNullException` si `values` vaut `null`.
- **Utilitaires de source Lua (`Ludork.Plugin.Abstractions.LuaSourceTokens`, `LuaIdentifier`) :** `LuaSourceTokens.Read(source, token, lineComment)` tokenise le source Lua et signale chaque commentaire de ligne court via le rappel facultatif, sous la forme d’une plage `[start, end)` indexée à partir de zéro, allant de `--` jusqu’au saut de ligne ou à la fin de l’entrée (les commentaires longs et les littéraux de chaîne sont ignorés). `LuaIdentifier.IsValid(name)` vérifie si un nom isolé est un identifiant Lua valide qui n’est pas un mot-clé.

## Stocker des secrets

Utilisez le `SecretStore` propre à l’extension, obtenu depuis le contexte de commande :

```csharp
await context.SecretStore.WriteAsync(
    "api-key",
    apiKey,
    context.CancellationToken);
string? stored = await context.SecretStore.ReadAsync(
    "api-key",
    context.CancellationToken);
```

- **Backends par plateforme :** `ContainsAsync`, `ReadAsync`, `WriteAsync` et `DeleteAsync` stockent les identifiants dans le Gestionnaire d’identification Windows ou le Trousseau d’accès macOS, sans repli sur un fichier en clair. Sous Linux, les lectures utilisent des variables d’environnement tandis que les écritures et suppressions lèvent une exception nommant la variable requise (`LUDORK_PLUGIN_SECRET_<hash>` pour les extensions globales ; `LUDORK_PROJECT_PLUGIN_SECRET_<hash>` pour les extensions de projet).
- **Portée :** les identifiants globaux sont isolés par ID d’extension ; les identifiants de projet incluent la portée du projet, si bien que des ID d’extension et des noms de secrets identiques dans des projets différents n’entrent jamais en collision.
- **Règles de manipulation :** gardez des noms de clés logiques stables et dédiés à un seul usage. Ne copiez jamais un secret récupéré dans des fichiers de paramètres, des diagnostics, des URL ou des journaux de conversation.

## Localiser l’UI de l’extension

Lisez `IPluginRegistrar.EditorLanguage` pendant `Register` et chargez les ressources de chaînes correspondantes livrées dans le répertoire de votre extension, avec un repli explicite tel que `en_GB`. `PluginMenuCommand.Label` et `PluginMapContextMenuCommand.Label` doivent tous deux être localisés avant l’inscription, et les titres de fenêtre, boutons, messages de validation et diagnostics doivent être localisés dans l’extension — l’hôte ne traduit jamais les chaînes d’une extension.

- **`Ludork.Plugin.Abstractions.PluginLocalizer` :** `LoadDirectory(pluginDirectory, language)` lit `locales/<language>.json` et ne se rabat sur l’intégralité du fichier `en_GB.json` que lorsque le fichier demandé est absent. `LoadCatalog(localePath, language)` lit un objet JSON indexé par clé de langue et se rabat sur `en_GB` clé par clé. `Text(key)` retourne la clé elle-même lorsqu’elle est absente, et `Format(key, arguments)` utilise la culture actuelle.
- **Séparation des catalogues du jeu :** la localisation du jeu est un flux de travail distinct sur les données du projet ; ne réutilisez jamais les fichiers de locale d’UI d’une extension comme catalogue de textes du runtime du jeu.
- **Chaînes Lua générées (`Ludork.Plugin.Abstractions.LuaStringLiteral`) :** utilisez `Quote(string)` ou `Append(StringBuilder, string)` pour produire des littéraux Lua complets entre guillemets doubles, qui échappent les guillemets, les barres obliques inverses et les caractères de contrôle ASCII tout en préservant le texte Unicode (y compris les caractères de contrôle C1) en UTF-8. Comme les échappements décimaux Lua encodent des octets et non des points de code Unicode, ne convertissez jamais directement des points de code non ASCII en échappements décimaux.

> **Remarque :** `IAvaloniaPluginUserInterface` n’expose que la fenêtre propriétaire — jamais les contrôles, services ou styles de l’éditeur. L’importateur d’extensions rejette les fichiers XAML isolés, et l’hôte ne prend pas en charge le changement de langue à chaud pour les extensions déjà chargées.