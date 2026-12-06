# Manifeste et extension minimale

Générez un modèle d’extension C# 13 directement depuis l’éditeur, ou écrivez vous-même une extension source minimale qui ajoute une commande au menu Aide, pour Ludork 1.0.0 et versions ultérieures.

## Prérequis

- SDK .NET 9 (facultatif ; requis uniquement si vous utilisez un fichier `.csproj` d’IDE pour les diagnostics et les compilations locales).
- Accès à `Ludork.Plugin.Abstractions` depuis le dépôt Ludork ou le kit de développement de l’éditeur.
- Un ID d’extension unique dans sa portée effective et un espace de noms CLR correspondant.

## Modèle généré

Ouvrez **Extensions → Gérer les extensions...** et sélectionnez **Nouvelle extension...** pour créer un répertoire d’extension prêt à être modifié, dans la portée choisie, globale ou projet actuel :

```text
<plugin-id>/
├── plugin.json
├── Plugin.cs
└── PluginWindow.cs   (Avec fenêtre uniquement)
```

Le manifeste généré définit `version` à `1.0.0`, `minimumEditorVersion` à la version actuelle de l’éditeur et `entryType` à `Ludork.UserPlugins.Plugin`. Comme chaque extension est compilée dans son propre assembly, les modèles générés peuvent partager ce nom de type CLR :

```csharp
using Ludork.Plugin.Abstractions;

namespace Ludork.UserPlugins;

public sealed class Plugin : IEditorPlugin
{
    public void Register(IPluginRegistrar registrar)
    {
    }
}
```

**Avec fenêtre** (par défaut) ajoute un `PluginWindow : Window` indépendant, stylé avec le thème de l’hôte ; **Logique seule** ne génère que `plugin.json` et `Plugin.cs`. Aucun des deux modèles n’inscrit de commandes, n’ouvre de fenêtre automatiquement ni ne génère de XAML ou de fichier `.csproj`. Ajoutez vos inscriptions et votre logique, puis redémarrez Ludork pour charger le code source mis à jour.

## Exemple de commande écrite à la main

L’exemple ci-dessous crée une extension source complète qui ajoute une commande au menu **Aide**, avec un `.csproj` facultatif pour l’analyse par l’IDE.

### Répertoire source

```text
MyPlugin/
├── plugin.json
├── MyPlugin.cs
└── MyPlugin.csproj
```

Ludork prend en charge un unique format d’extension en répertoire source. L’éditeur compile les fichiers `.cs` dans l’ordre des chemins relatifs, en C# 13, avec les types référence nullable activés, `unsafe` autorisé et les optimisations Release. L’hôte ne restaure jamais de packages NuGet et ne charge jamais d’assembly d’entrée précompilé.

### Écrire `plugin.json`

```json
{
  "schemaVersion": 1,
  "id": "Example.MyPlugin",
  "name": "My Plug-in",
  "version": "1.0.0",
  "minimumEditorVersion": "1.0.0",
  "entryType": "Example.MyPlugin.Plugin"
}
```

| Champ | Contrat |
|---|---|
| `schemaVersion` | Version du schéma du manifeste ; doit valoir `1` |
| `id` | Identifiant contenant uniquement des lettres ASCII, des chiffres, des points, des tirets ou des tirets bas |
| `name` | Nom d’affichage non vide |
| `version` | Chaîne de version acceptée par l’analyse de `Version` .NET |
| `minimumEditorVersion` | Version minimale de l’éditeur, analysée comme un `Version` .NET |
| `entryType` | Nom de type CLR qualifié par l’espace de noms, comparé en respectant la casse |

Tous les noms de propriétés JSON sont sensibles à la casse.

### Ajouter le type d’entrée

```csharp
using Ludork.Plugin.Abstractions;
using System;
using System.Threading.Tasks;

namespace Example.MyPlugin;

public sealed class Plugin : IEditorPlugin
{
    public void Register(IPluginRegistrar registrar)
    {
        ArgumentNullException.ThrowIfNull(registrar);
        PluginMenuCommand command = new(
            "Example.MyPlugin.About",
            PluginMenuLocation.Help,
            500,
            "My Plug-in",
            ShowMessageAsync);
        registrar.RegisterMenuCommand(command);
    }

    private static async Task<PluginResult> ShowMessageAsync(
        PluginMenuContext context)
    {
        await context.UserInterface.ShowMessageAsync(
            "My Plug-in",
            "The plug-in is loaded.",
            PluginMessageKind.Information,
            context.CancellationToken);
        return PluginResult.Completed();
    }
}
```

Le type d’entrée doit être `public`, non abstrait, implémenter `IEditorPlugin` et exposer un constructeur public sans paramètre. Les ID d’extension et les ID de commande doivent être uniques au sein de l’ensemble effectif des extensions globales et du projet actuel ; des portées de projet distinctes peuvent réutiliser des ID.

### Ajouter un projet IDE facultatif

```xml
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net9.0</TargetFramework>
    <LangVersion>13.0</LangVersion>
    <Nullable>enable</Nullable>
    <ImplicitUsings>disable</ImplicitUsings>
  </PropertyGroup>
  <ItemGroup>
    <ProjectReference Include="..\..\Editor\Ludork.Plugin.Abstractions\Ludork.Plugin.Abstractions.csproj">
      <Private>false</Private>
    </ProjectReference>
  </ItemGroup>
</Project>
```

Ajustez le chemin relatif à la disposition de votre copie de travail (les extensions officielles sous `Plugins/` atteignent `Editor/Ludork.Plugin.Abstractions` avec `..\..`). Ce fichier projet est strictement réservé aux diagnostics de l’IDE : tout code source `.cs` destiné à l’exécution doit rester dans le répertoire de l’extension importée et ne dépendre que des références fournies par l’hôte.

### Importer et redémarrer

[Importez le répertoire `MyPlugin` complet et redémarrez Ludork](<Installer et gérer les extensions.md#importer-une-extension-tierce>).