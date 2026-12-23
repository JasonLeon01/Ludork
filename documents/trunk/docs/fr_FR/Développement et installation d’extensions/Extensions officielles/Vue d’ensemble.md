# Vue d’ensemble des extensions officielles

Ludork fournit des extensions C# officielles pour la localisation, la génération de cartes, la création de Blueprints et la gestion des ressources. Leurs répertoires source sous `Plugins/` servent aussi d’implémentations de référence de l’API publique des extensions.

## Extensions incluses

| Extension | Fonction |
|---|---|
| [Extension officielle Locale Tools](<Locale Tools.md>) | Ouvre le classeur de traduction, fournit des indications de texte dans l’éditeur et exporte les catalogues de langues Lua |
| [Extension officielle Random Map](<Random Map.md>) | Génère le terrain ou permet de prévisualiser et d’appliquer une zone de Tour magique avec ses acteurs grâce aux modèles MapML locaux |
| [Extension officielle Mota Map Fill](<Mota Map Fill.md>) | Remplit des régions de carte avec des portes, des ennemis et des récompenses en s’appuyant sur les dégâts de combat d’un joueur issu d’une sauvegarde |
| [Extension officielle Blueprint AI](<Blueprint AI.md>) | Discute d’un Blueprint existant et applique une proposition validée, que vous pouvez examiner, en une seule étape d’annulation |
| [Extension officielle Resource Cleanup](<Resource Cleanup.md>) | Détecte les ressources sans référence statique, protège les chemins inscrits dans la liste de conservation et déplace les candidats confirmés vers la corbeille du système |
| [Extension officielle General Data Blueprint Export](<General Data Blueprint Export.md>) | Crée les Blueprints d’Actor manquants pour les membres des données générales |

Pour la rédaction du classeur, l’intégration à Export et la résolution de `{ID}` dans le runtime avec l’extension officielle Locale Tools, consultez [Processus de localisation du jeu](<Processus de localisation du jeu.md>).

## Installation et gestion

Consultez [Installer et gérer les extensions](<../Installer et gérer les extensions.md>) pour les options de l’installateur, l’installation en ligne de commande, les exigences de redémarrage, les diagnostics d’état et les données conservées.

> **Avertissement :** l’installation des extensions officielles remplace, sur toutes les plateformes, la totalité des extensions globales et de projet existantes, leurs registres et leurs données. Fermez Ludork et sauvegardez tout ce dont vous avez besoin avant l’installation.