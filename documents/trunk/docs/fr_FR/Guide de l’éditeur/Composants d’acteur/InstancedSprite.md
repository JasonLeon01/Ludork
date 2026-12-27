# Composant InstancedSprite

Utilisez `Engine.InstancedSpriteComponent` pour dessiner plusieurs sprites ensemble et identifier chacun pendant le jeu. Par exemple, un acteur peut gérer une rangée d’arbres et signaler lequel le joueur a heurté. Le champ `texturePath` de l’acteur peut rester vide.

## Configurer un groupe

1. Dans la [liste des composants](<Vue d’ensemble.md#configuration>), ajoutez `instancedSpriteComp` au Blueprint ou ouvrez ce composant dans **Infos acteur** pour un acteur déjà placé.
2. Choisissez une image pour `texture`. Elle sert d’atlas commun à toutes les instances. Laissez `material` vide pour utiliser le rendu par défaut ou affectez un [matériau partagé](<../Matériaux.md#créer-et-affecter>).
3. Cliquez sur **Ajouter une instance**. Dans `textureRect`, sélectionnez une zone de l’atlas ou cliquez sur **×** pour rétablir **Texture entière**. Chaque zone doit tenir dans l’image.
4. Définissez `position` en pixels dans le repère de l’acteur : le pivot indiqué par `origin` (mesuré depuis le coin supérieur gauche de la zone sélectionnée) s’y place. Réglez `rotation` en degrés horaires, `scale` par axe (une valeur négative inverse l’axe) et `color` avec son canal alpha.
5. Faites un clic droit sur une entrée pour la dupliquer, la supprimer ou la déplacer dans la liste. Quand la liste a le focus, appuyez sur `Inser` pour ajouter une instance à la fin, sur `Ctrl+D` ou `Commande+D` pour dupliquer la sélection et sur `Suppr` pour la supprimer. Confirmez, enregistrez et lancez **Exporter**.

La numérotation suit l’ordre de dessin. Les dernières entrées recouvrent les premières. Le moteur dessine le groupe après le sprite principal de l’acteur, en un seul appel dans la passe de couleur principale. Pour intercaler un personnage entre deux rangées d’arbres, affectez les rangées à deux acteurs sur des calques de part et d’autre du personnage.

Le groupe reprend la teinte, l’opacité et le poids de l’éclairage de l’hôte. Sur une carte ordinaire avec transparence des obstacles activée, seules les instances des calques supérieurs dont le rectangle englobant transformé recoupe le sprite principal du joueur deviennent translucides ; chacune retrouve son opacité dès que le joueur s’éloigne, tandis que le sprite principal de l’hôte est évalué séparément. Cet effet ne s’applique pas aux mondes composites. Les instances reçoivent l’éclairage de la scène, mais ne projettent pas d’ombre et ne figurent pas dans les captures de réflexion.

## Surcharges et interactions

Un Blueprint enfant hérite du composant omis. Définir son propre composant remplace toute la configuration héritée. Dans **Infos acteur**, vous pouvez aussi ajouter un groupe à un seul acteur de la carte. Les membres omis héritent du Blueprint, mais la modification de la liste la remplace en entier. Supprimer la dernière entrée conserve une liste explicitement vide. Sélectionnez le composant surchargé et cliquez sur **−** pour rétablir le Blueprint ou retirer un groupe ajouté uniquement sur la carte.

Activez `collisionEnabled` sur l’acteur pour que le groupe bloque le passage. Chaque sprite visible occupe les cases couvertes par son cadre englobant après transformation, pixels transparents compris. Une case entre deux arbres reste libre si aucun ne l’occupe. Désactivez les collisions pour les objets que le joueur ramasse en passant dessus.

Utilisez les [identifiants stables des instances](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#instancedspritecomponent>) fournis par les résultats de détection ou par `getInstanceIds()` pour modifier les sprites individuellement. La suppression d’une entrée peut changer les numéros des autres. En Lua ou par des nœuds Blueprint, animez un sprite en changeant son rectangle de texture.

Sur un nœud d’ajout ou de mise à jour, ouvrez l’éditeur de l’entrée `instance` ou `instances` non connectée et saisissez les coordonnées de la région en pixels. L’atlas dépend du composant cible à l’exécution.
