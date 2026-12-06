# Dépannage des liaisons C++

Diagnostiquez et résolvez les erreurs courantes de Core bindgen, de compilation et de chemin Lua au runtime. Commencez par le premier diagnostic de Bindgen ou du compilateur, corrigez les problèmes de déclaration, de génération et de chemin au runtime dans cet ordre, et recompilez avant de rechercher les symptômes en aval.

## La déclaration n’est pas générée

Confirmez que le marqueur `BIND_*` se trouve sur une déclaration `public` analysée par le module, que l’en-tête appartient à l’ensemble d’entrées de liaison CMake du module et que la syntaxe de l’annotation correspond à [Référence des macros](<Référence des macros.md>).

## Le C++ compile, mais Lua ne trouve pas le membre

Vérifiez l’unité d’enregistrement générée, l’[ordre de chargement des modules](<Compilation et organisation des modules.md#charger-les-modules-du-runtime>) et le chemin Lua canonique : les classes et les fonctions libres non groupées s’enregistrent à la racine du module, tandis que les fonctions groupées s’enregistrent dans leur [groupe de fonctions](<Fonctions, événements et exécution.md#affecter-des-groupes-de-fonctions>).

## LuaLS voit un membre, mais pas Blueprint

Vérifiez si la méthode est intentionnellement marquée `metadata = false` (courant pour les helpers internes et les surcharges d’adaptation secondaires). Sinon, le fichier racine généré `*_meta.lua` inclut chaque `BIND_METHOD` logiquement public. Examinez les diagnostics de Bindgen plutôt que d’ajouter un doublon écrit à la main.

## Bindgen signale une méthode de métadonnées en double

Gardez dans les métadonnées la surcharge principale destinée à Blueprint et marquez les surcharges secondaires de conversion ou d’adaptation `metadata = false`. N’ajoutez pas de branches du générateur spécifiques à une surcharge et ne laissez pas une déclaration en écraser une autre silencieusement.

## La conversion de type échoue

Utilisez les types primitifs, STL, SFML et Core déclarés pris en charge, et incluez des déclarations inter-modules complètes. Ajoutez un support de conversion réutilisable via des adaptateurs ou des traits génériques — ne créez jamais de branche dans Bindgen fondée sur un nom de classe ou de membre de gameplay spécifique.

## La valeur par défaut des métadonnées est incorrecte

Placez `meta(...)` dans l’annotation de liaison propre à la propriété ou à la méthode et fournissez un `default` propre à l’annotation (voir [Référence des macros](<Référence des macros.md>) et [Métadonnées générées et stubs](<Métadonnées générées et stubs.md>)), puis recompilez pour régénérer les sorties.

Une option de premier niveau `default`, `success` ou `fail` sur une méthode ou une fonction libre échoue à la validation et exige `outpins(...)`. Voir [Fonctions, événements et exécution](<Fonctions, événements et exécution.md>) et [Référence des macros](<Référence des macros.md>) pour la distinction entre `outpins(...)` et `defaults`, et pour les règles des jetons en minuscules.
