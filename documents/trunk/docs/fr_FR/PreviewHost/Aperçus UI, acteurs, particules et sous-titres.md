# Aperçus UI, acteurs, particules et sous-titres

Chaque éditeur de ressources utilise PreviewHost pour afficher en direct l’apparence et le déroulement dans le temps, dans les limites de la [frontière aperçu/gameplay](<Vue d’ensemble.md#aperçu-et-gameplay>). Pour la disponibilité de l’hôte, les recompilations et les erreurs, voir [Compilation, publication et dépannage](<Compilation, publication et dépannage.md>).

## Aperçus UI

L’[Éditeur de ressources UI](<../Guide de l’éditeur/Éditeur de ressources UI.md>) rend la ressource créée sans exécuter son Controller Lua. Sélectionnez **Actualiser l’aperçu** pour afficher les modifications en attente ; après avoir modifié des contrôles natifs, recompilez le projet avant de vérifier le résultat.

Fournissez un contenu de substitution représentatif pour les zones qui dépendent du modèle. Utilisez `previewText` — qui fait partie des données `editor` du nœud, réservées à la conception — pour les chaînes d’exécution, et fournissez des entrées `#TAB` et `#ITEM` représentatives ainsi que des visuels du jeu afin que les onglets, les listes et les affichages de personnages restent lisibles pendant la création.

Les substituts ne sont pas des données de jeu de secours : le code métier doit fournir des libellés localisés et remplir les collections dynamiques avant l’affichage. Voir le [processus de création d’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) pour la propriété à l’exécution.

Sélectionnez une animation dans la Chronologie, puis utilisez la lecture, la pause, l’arrêt et le déplacement manuel de la tête de lecture pour l’inspecter sans modifier la disposition des Slots enregistrée. Sans animation sélectionnée, le Concepteur affiche l’apparence de l’UI créée. Voir [Chronologie UI](<../Guide de l’éditeur/Éditeur de ressources UI.md#chronologie-danimation>) pour les définitions d’animation, les animations Global héritées et les surcharges d’instance.

Pour la modification des ressources imbriquées et des modèles répétés, voir [Éditeur de ressources UI](<../Guide de l’éditeur/Éditeur de ressources UI.md>) ; les propriétés des contrôles, les enfants et les règles de Slot sont documentés dans [Contrôles UI de la palette](<../Guide de l’éditeur/Contrôles UI de la palette.md>).

## Aperçus d’acteurs

Sélectionner un fichier JSON Blueprint dans un sélecteur de fichiers affiche un aperçu de son apparence et de son animation actuelles, y compris les modifications non enregistrées. Une apparence ou une texture manquante affiche l’icône du fichier.

Les miniatures de l’**Explorateur de fichiers** et les surfaces d’édition de Blueprint d’acteur affichent les apparences résolues : la région de texture, l’animation de personnage, `surfaceProperties`, `material` et `materialParameters` proviennent des valeurs courantes du Blueprint, les instances de carte appliquant leurs propres surcharges. Toute modification des valeurs par défaut héritées (y compris Annuler/Rétablir) actualise les aperçus concernés.

L’aperçu dans l’éditeur de Blueprint inclut les acteurs enfants et les effets des émetteurs. La modification d’un Blueprint enfant, d’une particule ou d’une courbe utilisée par cette particule actualise l’aperçu du parent sans avoir à le rouvrir. Le cadrage tient compte des sprites visibles et de la position des émetteurs, y compris pour les groupes de sprites éloignés de l’origine d’un acteur sans texture principale. Les scènes statiques se redessinent lors des modifications. Les animations, particules et matériaux continuent à évoluer tant que l’aperçu est visible.

Voir [Placement des acteurs et Infos acteur](<../Guide de l’éditeur/Blueprints, fonctions communes et acteurs.md#placement-des-acteurs-et-infos-acteur>) pour la sélection des Blueprints et la modification des instances, et [Aperçus de carte et de monde](<Aperçus de carte et de monde.md>) pour l’éclairage de carte, les aides de sélection et l’affichage du Débogage en direct.

## Aperçus de matériaux

Les aperçus de matériaux, d’acteurs, de cartes et d’UI reçoivent les instantanés de matériaux non enregistrés, que l’hôte natif compile en mémoire sans modifier les fichiers exportés. Un aperçu invalide affiche une erreur plutôt qu’un rendu obsolète. Voir [Aperçu et diagnostic](<../Guide de l’éditeur/Matériaux.md#aperçu-et-diagnostic>) pour le compilateur partagé, les contrôles d’aperçu et la navigation entre erreurs.

## Aperçus de particules

Ouvrez une particule depuis **Base de données → Aperçu des particules communes** (`F6`) ou l’**Explorateur de fichiers**. L’aperçu peut isoler la piste sélectionnée et fournit des contrôles Lire/Pause, Arrêter, Redémarrer, pas de simulation unique, saisie du temps, positionnement, vitesse de lecture et zoom.

Isoler une piste enfant masque sa source tout en maintenant sa simulation. Le panneau repliable des paramètres liste les noms, types et pistes associées, et permet de modifier les valeurs en direct sans relancer la lecture ni toucher à la ressource, à l’état du document ou à l’historique d’annulation. Vous pouvez réinitialiser une valeur ou l’ensemble ; les remplacements persistent après un redémarrage ou un changement de piste, conservent les noms et types correspondants au rechargement, et s’effacent à la fermeture de l’aperçu.

Un pas avance de `1 / simulationRate` secondes. Le positionnement met la lecture en pause et peut prendre plus de temps pour les instants éloignés. Ces contrôles ne modifient pas la ressource enregistrée. Les modifications des pistes, des propriétés et des étiquettes temporelles suivent le processus normal Enregistrer et Annuler. Une graine de ressource fixe permet une création reproductible sur le même runtime et le même GPU, mais pas une simulation déterministe entre appareils.

Activez **Repères du ruban** pour examiner l’axe, les points d’échantillonnage et les bords de largeur. Pour une [traînée](<../Guide de l’éditeur/Particules communes.md#rubans-et-traînées>), choisissez **Va-et-vient** pour retrouver le même mouvement à la relecture et lors des sauts temporels, **À la souris** (maintenez le bouton gauche enfoncé pendant la lecture ; chaque nouveau glissement ouvre une section distincte) pour tracer un parcours, ou **Immobile** pour laisser l’hôte sur place.

La lecture normale applique les [règles des pistes sonores](<../Guide de l’éditeur/Particules communes.md#pistes-sonores>) du jeu, dont la limite de 16 déclenchements par émetteur et par mise à jour. **Couper le son**, la pause, l’arrêt et la fermeture de l’aperçu libèrent les extraits en cours, tandis que le pas à pas, les sauts temporels et la reconstruction restent silencieux. Si un fichier audio manque, si sa durée est illisible ou si la lecture ne démarre pas, l’aperçu garde le chemin et la cause affichés sur les images suivantes (les erreurs de chargement, de rendu et de courbe restant prioritaires) jusqu’à la pause, l’arrêt, la coupure du son, le rechargement, un saut temporel ou la fermeture. Les modifications des événements sonores s’enregistrent et s’annulent, tandis que les repères, les mouvements d’essai, le tracé à la souris et le réglage du son restent propres à la session.

Pour observer la [distorsion](<../Guide de l’éditeur/Particules communes.md#distorsion>), appuyez-vous sur la grille par défaut ou sur une image du projet choisie dans **Fond de l’aperçu** (effacez-la pour restaurer la grille). Mettez la lecture en pause et basculez **Distorsion** pour comparer la même image sans perdre la position de lecture. Ces commandes n’affectent ni la ressource ni l’historique d’annulation. Sans image sélectionnée ni grille de distorsion, les modes `multiply` et `screen` utilisent un fond gris moyen opaque afin de rendre visibles les variations de luminosité.

Des ressources manquantes ou des capacités GPU non prises en charge signalent une erreur ; l’aperçu de particules utilise l’implémentation GPU native, sans solution de secours CPU. Voir [Particules communes](<../Guide de l’éditeur/Particules communes.md>) pour les champs de ressource, les règles d’émission et de propriété, les exigences GPU et les limites de fonctionnalités.

## Aperçus de sous-titres

Ouvrez un document sous `Data/Subtitles` dans l’[Éditeur de sous-titres](<../Guide de l’éditeur/Sous-titres de vidéo.md>). Utilisez Lire/Pause, Arrêter, le temps actuel, la tête de lecture de la chronologie et la langue d’aperçu pour vérifier le calage temporel. Sans vidéo de référence, la lecture utilise un fond uni et s’arrête au temps de fin de la dernière section. Un document de sous-titres vide est modifiable.

Sélectionnez une vidéo du projet comme référence temporaire, ou effacez-la pour revenir au fond uni. La vidéo préserve son rapport d’aspect et lit un audio synchronisé avec un bouton Muet ; le positionnement met l’audio en pause et restaure l’état de lecture précédent une fois terminé. La durée de l’aperçu est la plus longue entre la durée de la vidéo et celle des sous-titres ; les sous-titres postérieurs à la fin de la vidéo apparaissent sur le fond uni.

Sélectionner une vidéo dans un projet sans FFmpeg signale qu’il ne s’agit pas d’un projet FFmpeg, tandis que la modification des sous-titres et l’aperçu sur fond uni fonctionnent normalement. La vidéo de référence, la langue d’aperçu, la tête de lecture et le mode Muet relèvent de l’état de session de la fenêtre et ne sont pas enregistrés dans le document de sous-titres.

L’aperçu natif et la lecture à l’exécution partagent la mise en page des sous-titres. Les données de sous-titres, la modification des langues, la police, le retour à la ligne et les règles de mise en page sont documentés dans [Sous-titres de vidéo](<../Guide de l’éditeur/Sous-titres de vidéo.md>).
