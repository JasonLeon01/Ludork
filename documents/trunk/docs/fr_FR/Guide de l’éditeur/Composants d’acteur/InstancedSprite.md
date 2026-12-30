# Composant InstancedSprite

Utilisez `Engine.InstancedSpriteComponent` pour dessiner plusieurs sprites ensemble et identifier chacun pendant le jeu. Par exemple, un acteur peut gérer une rangée d’arbres et signaler lequel le joueur a heurté. Le champ `texturePath` de l’acteur peut rester vide.

## Configurer un groupe

1. Dans la [liste des composants](<Vue d’ensemble.md#configuration>) du Blueprint, ajoutez un **Composant de sprites instanciés** et nommez-le `Trees`. Sélectionnez `Trees` pour modifier ses membres sous la liste. Chaque acteur peut avoir un seul groupe de ce type.
2. Choisissez une image pour `texture`. Elle sert d’atlas commun à toutes les instances. Laissez `material` vide pour utiliser le rendu par défaut ou affectez un [matériau partagé](<../Matériaux.md#créer-et-affecter>).
3. Cliquez sur **Ajouter une instance**. Dans `textureRect`, sélectionnez une zone de l’atlas ou cliquez sur **×** pour rétablir **Texture entière**. Chaque zone doit tenir dans l’image.
4. Définissez `position` en pixels dans le repère de l’acteur : le pivot indiqué par `origin` (mesuré depuis le coin supérieur gauche de la zone sélectionnée) s’y place. Réglez `rotation` en degrés horaires, `scale` par axe (une valeur négative inverse l’axe) et `color` avec son canal alpha.
5. Faites un clic droit sur une entrée pour la dupliquer, la supprimer ou la déplacer dans la liste. Quand la liste a le focus, appuyez sur `Inser` pour ajouter une instance à la fin, sur `Ctrl+D` ou `Commande+D` pour dupliquer la sélection et sur `Suppr` pour la supprimer. Enregistrez le Blueprint et lancez **Exporter**.

La numérotation suit l’ordre de dessin. Les dernières entrées recouvrent les premières. Le moteur dessine le groupe après le sprite principal de l’acteur, en un seul appel dans la passe de couleur principale. Pour intercaler un personnage entre deux rangées d’arbres, affectez les rangées à deux acteurs sur des calques de part et d’autre du personnage.

Le groupe reprend la teinte, l’opacité et le poids de l’éclairage de l’hôte. Sur une carte ordinaire avec transparence des obstacles activée, seules les instances des calques supérieurs dont le rectangle englobant transformé recoupe le sprite principal du joueur deviennent translucides ; chacune retrouve son opacité dès que le joueur s’éloigne, tandis que le sprite principal de l’hôte est évalué séparément. Cet effet ne s’applique pas aux mondes composites. Les instances reçoivent l’éclairage de la scène, mais ne projettent pas d’ombre et ne figurent pas dans les captures de réflexion.

Dans l’aperçu du Blueprint ou de la carte, lorsque le sprite principal de l’hôte s’anime, le groupe suit la même colonne si les images ont le même nombre de colonnes complètes, sans colonne partielle. Donnez à chaque instance un `textureRect` explicite de même taille que celui de l’hôte et choisissez la même colonne de départ. Chaque instance conserve sa ligne. Pour une créature animée sur quatre images, chaque partie du corps peut ainsi occuper une ligne différente d’un atlas de quatre colonnes.

Si la disposition diffère ou si l’animation de l’hôte est désactivée, le groupe reste fixe dans l’aperçu. Le débogage en direct affiche les images transmises par le jeu. Pour synchroniser le groupe en jeu, mettez à jour les rectangles en fonction de l’image courante de l’hôte dans un Blueprint ou en Lua.

## Surcharges et interactions

Un Blueprint enfant peut surcharger les membres du groupe hérité. Dans **Infos acteur**, sélectionnez le groupe existant pour modifier un acteur placé. Les instances de carte et le code du jeu ne peuvent ni ajouter, ni remplacer, ni supprimer le composant. Vous pouvez toujours ajouter, retirer et modifier les sprites de ce groupe.

Modifier `instances` remplace toute la liste. Supprimer la dernière entrée conserve le composant. La liste du type intégré est vide par défaut. Dans le Blueprint qui déclare le composant, l’éditeur omet alors `attrs.instances` et désactive son bouton de réinitialisation. Dans un Blueprint enfant ou sur une instance de carte, vider la liste héritée enregistre la surcharge `[]`. La liste reste vide si le parent ajoute des sprites. Réinitialisez ce membre pour hériter à nouveau de la liste.

Changer `material` efface les paramètres du matériau précédent. Définissez les valeurs de `materialParameters` sur le composant, indépendamment du matériau de l’acteur. Si vous choisissez un autre matériau que celui du parent, l’éditeur conserve les paramètres que vous saisissez même quand leurs valeurs coïncident avec celles du parent.

Si le matériau change ailleurs pendant que vous modifiez ses paramètres dans **Infos acteur**, l’éditeur refuse la saisie en cours, vous avertit et actualise le panneau. Si plusieurs acteurs sont sélectionnés, il suffit que le matériau de l’un d’eux change pour que la saisie soit annulée pour toute la sélection. Vérifiez le matériau actuel avant de saisir à nouveau la valeur.

L’éditeur vérifie le groupe avec les surcharges des Blueprints enfants et des acteurs placés. Si un atlas plus petit laisse une zone surchargée hors de l’image, ajustez ou réinitialisez cette zone au préalable. L’export vérifie aussi les groupes déclarés dans les métadonnées des classes Lua, même pour un Blueprint sans composant local.

Activez `collisionEnabled` sur l’acteur pour que le groupe bloque le passage. Chaque sprite visible occupe les cases couvertes par son cadre englobant après transformation, pixels transparents compris. Une case entre deux arbres reste libre si aucun ne l’occupe. Désactivez les collisions pour les objets que le joueur ramasse en passant dessus.

Utilisez les [identifiants stables des instances](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#instancedspritecomponent>) fournis par les résultats de détection ou par `getInstanceIds()` pour modifier les sprites individuellement. La suppression d’une entrée peut changer les numéros des autres. En Lua ou par des nœuds Blueprint, animez un sprite en changeant son rectangle de texture.

Saisissez le nom exact du groupe, par exemple `Trees`, dans **Rechercher un composant par nom**. Reliez sa sortie `component` à [**Cast To InstancedSpriteComponent**](<../../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#connexions-typées>), puis reliez `result` à **Is Valid Value** et à l’entrée `self` de **Ajouter une instance**. Utilisez **IF** pour exécuter l’ajout uniquement si le résultat est valide. Si vous renommez le groupe, mettez à jour le nom recherché.

Sur un nœud d’ajout ou de mise à jour, ouvrez l’éditeur de l’entrée `instance` ou `instances` non connectée et saisissez les coordonnées de la région en pixels. L’atlas dépend du composant cible à l’exécution.
