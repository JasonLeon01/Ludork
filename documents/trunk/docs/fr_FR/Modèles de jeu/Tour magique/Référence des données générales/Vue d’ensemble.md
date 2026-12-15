# Vue d’ensemble de la référence des données générales

Référence des sept schémas de données générales livrés avec le modèle Tour magique (`Class`, `Enemy`, `Equip`, `Item`, `Player`, `Special` et `State`). Les données générales sont des données de projet et non des énumérations figées du moteur : chaque projet peut librement modifier ou étendre ces schémas.

## Emplacement des données

Chaque type réside dans `Data/General/<Type>.json`. Modifiez les schémas, les membres et les graphes de capacité des membres dans **Base de données → Données générales** (`F10`) ; voir [Données générales et configuration des textes](<../../../Guide de l’éditeur/Données générales et configuration des textes.md#structure-des-types>) pour les types de champs et les modules générés.

## Schémas intégrés

| Schéma | Rôle | Événements de membre |
|---|---|---|
| [Class](<Class.md>) | Préréglages de classes de joueur : nom affiché, description et `slot`, qui associe les emplacements d’équipement à l’équipement initial. | — |
| [Enemy](<Enemy.md>) | Statistiques des ennemis (`MAXHP`, `ATK`, `DEF`, `EXP`, `GOLD`), `drops` (chemins de Blueprint avec décalages en cellules de carte), paramètres `special` et effets d’attaque. | — |
| [Equip](<Equip.md>) | Enregistrements d’équipement : icône, clé de l’emplacement `Class` cible et modificateurs de statistiques `attrPlus` appliqués tant que l’objet est équipé. | `onEquip`, `onUnequip` |
| [Item](<Item.md>) | Objets d’inventaire : indicateur `usable`, `price` en boutique (et prix de vente dérivé), icône et affichage du nombre d’objets empilés via `cost`. | `onDrop`, `onUse` |
| [Player](<Player.md>) | Préréglages de joueur : membre `CLASS` référencé, plus PV, statistiques, expérience, or, niveau et effets d’attaque de départ. | — |
| [Special](<Special.md>) | Enregistrements de présentation uniquement (nom, description et icône) pour les traits spéciaux des ennemis, dont les paramètres résident dans `Enemy.special`. | — |
| [State](<State.md>) | Effets de statut, y compris la possibilité d’incrémenter le nombre de cumuls d’un état existant via `stackable`. | `onWalk`, `onHookTriggered` |

- **Références d’énumérations :** les références entre types utilisent des schémas d’énumération fondés sur des ID de chaînes — `Player.CLASS` utilise `Enums.GeneralData.Class`, les clés de `Enemy.special` utilisent `Enums.GeneralData.Special`, et les clés d’attaque `animationKey` et `particleKey` utilisent respectivement `Enums.Animation` et `Enums.Particle`.
- **Événements de membre :** activés explicitement via `Source.Gameplay.GeneralDataGraphAbility` (un nœud de départ manquant renvoie `NoGraph`). Voir la page de chaque schéma pour les appelants et les contextes d’événement.

## Chaînes d’affichage entre accolades

Les champs d’affichage peuvent stocker des clés de localisation telles que `{WARRIOR}`, résolues au moment de l’affichage et non du chargement. Voir [Workflow de localisation du jeu](<../../../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md#runtime>) pour le formatage et le changement de langue.