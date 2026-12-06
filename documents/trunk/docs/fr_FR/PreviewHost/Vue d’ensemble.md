# PreviewHost

PreviewHost fournit le rendu natif des aperçus de l’éditeur pour les cartes, les mondes, les acteurs, l’UI, les particules et les sous-titres. Utilisez cette section pour travailler avec chaque surface d’aperçu, préparer le runtime d’aperçu et comprendre comment les images parviennent à l’éditeur.

## Choisir un aperçu

| Aperçu | Point d’entrée | Guide |
|---|---|---|
| Cartes, mondes et miniatures de cartes enfants | Fenêtre d’affichage de carte et canevas du monde de l’espace de travail principal | [Aperçus de carte et de monde](<Aperçus de carte et de monde.md>) |
| Ressources UI et leurs animations | Concepteur et Chronologie de l’Éditeur de ressources UI | [Aperçus UI](<Aperçus UI, acteurs, particules et sous-titres.md#aperçus-ui>) |
| Apparences d’acteurs | Miniatures de l’Explorateur de fichiers, sélecteurs de fichiers, aperçus Blueprint et acteurs placés sur la carte | [Aperçus d’acteurs](<Aperçus UI, acteurs, particules et sous-titres.md#aperçus-dacteurs>) |
| Particules communes | Éditeur de particules | [Aperçus de particules](<Aperçus UI, acteurs, particules et sous-titres.md#aperçus-de-particules>) |
| Sous-titres de vidéo | Éditeur de sous-titres | [Aperçus de sous-titres](<Aperçus UI, acteurs, particules et sous-titres.md#aperçus-de-sous-titres>) |

## Aperçu et gameplay

Les aperçus de l’éditeur affichent le contenu en cours de création. Les aperçus de carte et d’apparence d’acteurs résolvent les données visuelles sans exécuter la création d’acteurs, le Tick ni les événements de gameplay Blueprint, et le Concepteur UI rend les ressources créées sans exécuter leurs Controllers Lua. Les éditeurs de particules et de sous-titres fournissent chacun des contrôles de lecture dédiés, documentés dans les guides ci-dessus.

Utilisez **Lancer** pour tester le gameplay. Le **Débogage en direct** inspecte un jeu en cours d’exécution avec ses propres permissions de modification, et sa fenêtre d’affichage de carte suit les [règles d’affichage des aperçus de carte](<Aperçus de carte et de monde.md>). Voir [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour l’exécution du jeu et la modification en direct.

## Préparer ou développer PreviewHost

- [Compilation, publication et dépannage](<Compilation, publication et dépannage.md>) couvre la préparation des projets **C++ Source** et **Standalone**, les artefacts runtime, les recompilations et l’empaquetage du jeu final.
- [Architecture et flux de données](<Architecture et flux de données.md>) couvre le rendu partagé, les mises à jour de scène, le transport des images et les diagnostics.