# Composants d’acteur

Dans le panneau **Composants** d’un Blueprint d’acteur, sélectionnez la racine **Actor** pour modifier les variables de l’acteur. Sélectionnez un composant sous la racine pour afficher ses membres au même endroit. Chaque composant occupe une ligne, même s’il crée un acteur enfant.

| Composant | Par acteur | Rôle |
|---|---|---|
| [Composant d’affichage](<Billboard.md>) | Un au maximum | Empiler des images et du texte au-dessus de l’acteur |
| [Composant d’éclairage](<Light.md>) | Un au maximum | Faire suivre l’acteur par une lumière ponctuelle |
| [Composant émetteur](<Emitter.md>) | Plusieurs | Positionner et régler séparément des effets de particules |
| [Composant de sprites instanciés](<InstancedSprite.md>) | Un au maximum | Dessiner plusieurs sprites d’un atlas et identifier les instances touchées |
| [Composant d’acteur enfant](<ChildActor.md>) | Plusieurs | Créer un acteur enfant à une position relative |

## Configuration

Choisissez **Ajouter un composant**, puis un type. L’éditeur reprend le nom du type, par exemple `EmitterComponent`, et ajoute un numéro si nécessaire. Chaque nom est unique sur l’acteur, composants hérités compris, et tient compte de la casse. Nommez par exemple deux émetteurs `Smoke` et `Sparks` pour régler la fumée et les étincelles séparément.

Un clic droit sur un composant ouvre son menu. Quand la liste a le focus, utilisez `Ctrl+C` et `Ctrl+V` (`⌘C` et `⌘V` sur macOS) pour copier et coller. La copie conserve les valeurs en vigueur, y compris celles héritées. Le collage enregistre uniquement les valeurs qui diffèrent des valeurs par défaut du type de composant dans le projet cible. Seuls ces membres ont un bouton de réinitialisation actif. Si le nom est pris, le collage ajoute un suffixe tel que `_2`.

Un clic droit sur la racine ou dans une zone vide désactive les commandes **Copier**, **Renommer** et **Supprimer**. Impossible d’ajouter ou de coller un second composant d’éclairage, d’affichage ou de sprites instanciés, même si le premier est hérité.

- **Renommer** (`F2`) met à jour les surcharges correspondantes dans les Blueprints enfants et les cartes. Vérifiez les scripts et les entrées de graphe qui utilisent l’ancien nom sous forme de texte. Les sauvegardes existantes peuvent aussi le contenir.
- **Supprimer** (`Suppr` ou `Retour arrière`) affiche les ressources concernées si des Blueprints enfants ou des instances sur la carte surchargent le composant. La confirmation supprime également ces surcharges. Annulez l’opération dans le Blueprint d’origine pour rétablir le composant et ses surcharges ensemble. Si une ressource référencée a été déplacée ou supprimée, rétablissez-la à son emplacement initial avant de réessayer.

## Héritage et surcharges d’instance

Renommez ou supprimez un composant dans le Blueprint qui le déclare. Un Blueprint enfant peut surcharger certains membres. Sur la carte, l’acteur hérite de ces valeurs. Dans **Infos acteur**, sélectionnez la racine ou un composant existant pour modifier les valeurs de cette instance. Seul le Blueprint définit la liste.

Dans le Blueprint qui déclare le composant, rétablir la valeur par défaut du type retire le membre de `attrs` et désactive son bouton de réinitialisation. Une valeur vide suit cette règle si le type la déclare explicitement comme valeur par défaut. En l’absence de valeur par défaut, un `null` autorisé reste enregistré.

Dans un Blueprint enfant ou sur une instance de carte, saisir la valeur héritée d’un membre ordinaire supprime la surcharge. Par exemple, si le rayon de lumière du parent vaut `16`, le ramener de `32` à `16` dans le Blueprint enfant lui permet de suivre les modifications futures du parent. Une liste vide, une valeur `null` autorisée ou des paramètres de matériau effacés restent des surcharges même si la valeur du parent est déjà vide. Utilisez le bouton de réinitialisation du membre pour rétablir l’héritage.

Dans l’éditeur de Blueprint, sélectionnez un composant de sprites instanciés et cliquez sur **Ouvrir le matériau** pour modifier le matériau partagé affecté. Si aucun matériau n’est affecté, **+** en crée un. Ces deux boutons sont absents du panneau **Infos acteur**.

Dans **Infos acteur**, **Tout réinitialiser** efface les surcharges de l’acteur et de ses composants sur cette instance. Enregistrez les documents concernés et lancez **Exporter** après toute modification d’un Blueprint.

Pour le format enregistré, consultez [les données des composants](<../../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#composants-nommés-des-acteurs>). En jeu, utilisez [l’API des composants](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#component>) pour retrouver un composant par son nom.
