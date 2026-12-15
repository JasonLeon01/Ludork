# Éditeur de ressources UI

Créez visuellement des écrans, fenêtres et parties réutilisables d’UI déclarative dans une fenêtre unique réunissant la **Palette**, la **Hiérarchie**, le **Concepteur**, les **Détails** et la **Chronologie d’animation**.

## Ouvrir ou créer une ressource

Choisissez **Jeu → Nouvelle ressource UI**, ou créez et ouvrez une ressource JSON sous `Data/UI` depuis l’Explorateur de fichiers. Voir [Workflow de création d’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) pour la propriété des ressources (`Parts/<Owner>` par rapport à `Shared`).

![Éditeur de ressources UI montrant la Palette, la Hiérarchie, le Concepteur et les Détails](../../../images/editor/ui-asset-editor.webp)

## Workflow de mise en page

1. Définissez la largeur et la hauteur de conception de la ressource.
2. Ajoutez un contrôle racine (`Engine.Canvas` pour la plupart des écrans).
3. Faites glisser les contrôles système ou les ressources de projet exposées depuis la **Palette** vers la **Hiérarchie** (voir [Contrôles UI de la Palette](<Contrôles UI de la palette.md>) pour comparer les contrôles intégrés).
4. Sélectionnez chaque nœud et configurez ses propriétés dans les **Détails**.
5. Configurez le Slot de chaque enfant selon les [règles d’enfants et de Slot](<Contrôles UI de la palette.md#enfants-et-slots>) de son conteneur.
6. Donnez à chaque nœud un nom clair et unique au sein de la ressource — les Views générées exposent ces noms comme clés typées de contrôles ou de Views enfants.
7. N’activez **Exposer dans la palette** que pour les ressources complètes et réutilisables destinées à apparaître dans la Palette du projet.
8. Enregistrez la ressource, puis cliquez sur **Exporter** dans la fenêtre principale pour générer la View Lua et les déclarations.

- Dans les **Détails**, cliquez sur la miniature d’une texture ou d’un habillage pour afficher l’image entière. Le rectangle de texture dispose de sa propre miniature à côté des quatre valeurs. La barre de progression affiche séparément le fond et le remplissage. Pour `CharacterView`, survolez le matériau pour voir son animation et vérifiez les textures surchargées dans `materialParameters`.
- **Cibles de dépôt dans la Hiérarchie :** déposez un élément de la Palette au milieu d’une ligne de conteneur pour ajouter un enfant, sur le quart supérieur ou inférieur d’une ligne pour insérer un nœud frère, ou sur l’espace vide de la Hiérarchie pour ajouter à la racine. Un double-clic sur un élément de la Palette l’insère selon la sélection active.
- **Changement de parent et Annuler :** déplacer un nœud dans un Canvas préserve sa position visuelle et ses dimensions fixes, tandis que les axes étirés s’adaptent à la taille disponible du nouveau parent ; la rotation et l’échelle restent intactes, si bien que des parents aux transformations différentes peuvent changer le rendu visuel. Réordonner au sein du même parent préserve le Slot. Chaque changement de parent, indentation ou désindentation constitue une étape Annuler.
- **Ressources imbriquées et WrapBox :** les ressources de projet imbriquées ne peuvent pas être développées ni modifiées en ligne — ouvrez la ressource source pour modifier son contenu interne. Un `WrapBox` contient un seul modèle d’enfant : le Concepteur rend chaque répétition, et modifier n’importe quelle répétition modifie ce modèle unique (voir l’[API WrapBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#wrapbox>)).

## Chronologie d’animation

La **Chronologie d’animation** liste les animations à gauche ; elle démarre sans sélection, avec un volet de détails vide et la pose UI créée. Faites un clic droit pour ajouter ou supprimer une animation locale, sélectionnez une animation pour modifier son nom, sa cible, sa durée, son pivot, ses pistes et ses clés, ou cliquez sur l’espace vide pour désélectionner. Les clés de couleur utilisent des composantes RGBA entières. Voir [Aperçus UI](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-ui>) pour la lecture et le parcours temporel.

Les nœuds de projet imbriqués listent en lecture seule les animations Global héritées de leur ressource source ; utilisez **Surcharger l’animation** pour créer une surcharge locale du même nom ciblant cette instance.

## Chemins de ressources et noms de nœuds

L’identité d’une ressource est son chemin sans extension, relatif à `Data/UI`, avec des séparateurs `/` et une casse exacte. Déplacer ou renommer une ressource met automatiquement à jour les références d’imbrication dans les JSON gérés ; le prochain **Exporter** régénère les Views et les déclarations ; mettez donc à jour les chemins `require` écrits à la main et les références aux nœuds renommés avant d’exporter. Voir [Schéma des ressources UI et registre des contrôles](<../Scripts Lua et Blueprint/UI déclarative/Schéma des ressources et registre des contrôles.md>).