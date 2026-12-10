# Dépannage

Utilisez ce guide pour diagnostiquer les échecs courants de projet, de Blueprint, de lancement, de ressources, de localisation et d’empaquetage dans les projets du Gameplay par défaut. Pour les plantages du C++ natif, les échecs de génération des liaisons ou les erreurs de chargement d’extensions, consultez les pages correspondantes de Développement C++ natif ou de Développement d’extensions.

## Le projet ne s’ouvre pas

Validez la syntaxe JSON de `Main.proj` et de chaque fichier chargé sous `Data`. Confirmez que tous les chemins restent dans la racine du projet, et restaurez les répertoires de projet manquants plutôt que d’ouvrir un paquet partiel.

## Un Blueprint ne s’enregistre pas

Les erreurs d’enregistrement signalent des parents, cycles d’héritage, nœuds, liens, broches ou valeurs par défaut invalides. Les Blueprints de Mixin de script exigent en outre un `scriptPath` relatif valide, un script renvoyant une table simple et un fichier `_meta.lua` correspondant ; voir [Processus de création des Mixins de script](<../Mixins de script/Processus de création.md>).

## Le jeu ne démarre pas

Inspectez la Console en partant de la première erreur signalée :

- **Ordre de compilation et d’exportation :** **Lancer** exécute **Compiler** (si nécessaire) avant **Exporter**. Les échecs de validation de l’exportation, les erreurs d’extensions et les échecs des hooks d’avant-exécution bloquent tous le lancement.
- **Scripts et modules :** vérifiez les fichiers Lua produits par **Exporter**, les modules natifs, le [script de démarrage](<../Runtime Lua et modules.md#entrée-et-ordre-des-modules>), l’ordre de chargement des modules Core et les diagnostics de protocole du runtime.
- **Échecs du cache de matériaux :** si `SceneInit` s’arrête pendant la préparation des matériaux, inspectez sa première erreur de génération ou de cache. Le cache d’exécution réside sous le répertoire de données utilisateur du jeu ; voir [Génération à l’exécution](<../../Guide de l’éditeur/Matériaux.md#génération-à-lexécution>).

## Un nœud est manquant

Vérifiez que le fichier de métadonnées ne contient que des données, renvoie `_METADATA`, déclare le membre avec `type = "function"` ou `type = "event"`, et réside hors de `Scripts/Mixins`. Pour les liaisons C++, recompilez afin que bindgen régénère les métadonnées.

## Une référence de ressource ou de données est rompue

Utilisez l’arborescence des références pour trouver la clé ou le chemin invalide. Voir [Ressources](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#assets>) pour les règles de renommage et de chemin, et [Structure des types](<../../Guide de l’éditeur/Données générales et configuration des textes.md#structure-des-types>) pour les références typées de données générales.

## Du texte localisé est manquant

Confirmez que les ID des fichiers de langue, la langue active et les arguments de format de `LOC` correspondent au texte du projet. Voir [Processus de localisation du jeu](<../../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md>) pour la configuration du classeur et de l’exportation.

## Le comportement empaqueté diffère

- **Environnement et chemins du runtime :** vérifiez les ressources empaquetées, les scripts, les modules natifs, la variante FFmpeg et l’[emplacement inscriptible de la configuration de jeu](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>). Ne déduisez jamais la plateforme des séparateurs de chemin ; lisez plutôt la globale `PLATFORM` injectée.
- **Empaquetage Android :** exige un projet C++ Source, une installation locale d’Android Studio et ses outils requis. Les erreurs d’empaquetage listent les prérequis manquants ; voir [Exécution, débogage et empaquetage](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour les chemins et versions attendus.
- **Signature Android :** confirmez que le chemin du keystore JKS ou PKCS12 est absolu et lisible, que l’alias de clé existe et que les deux mots de passe sont corrects. Corrigez les valeurs enregistrées obsolètes dans la boîte de dialogue et ressaisissez les mots de passe non enregistrés. Les exécutions en échec ne publient ni intermédiaires non signés ni APK partiels. Réutilisez la même clé de signature pour toutes les mises à jour d’une application installée.