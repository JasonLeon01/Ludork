# Composants d’acteur

Attachez à un acteur un comportement facultatif de présentation ou d’acteur enfant en configurant des composants comme valeurs par défaut de classe dans un Blueprint, ou en les remplaçant sur des instances de carte individuelles.

| Composant | Champ | Disponible sur | Rôle |
|---|---|---|---|
| [Billboard](<Billboard.md>) | `billboardComp` | `Engine.Actor` et classes dérivées | Pile d’images et de texte au-dessus de l’acteur |
| [Light](<Light.md>) | `lightComp` | `Engine.Actor` et classes dérivées | Lumière dynamique suivant la transformation de l’acteur |
| [Emitter](<Emitter.md>) | `emitterComp` | `Engine.Actor` et classes dérivées | Effet de particule commune attaché à l’acteur |
| [InstancedSprite](<InstancedSprite.md>) | `instancedSpriteComp` | `Engine.Actor` et classes dérivées | Dessiner plusieurs sprites à partir d’un atlas et identifier les instances touchées |
| [ChildActor](<ChildActor.md>) | `childActorComp` | `Source.MapActors.Enemy` du Gameplay par défaut et classes dérivées | Acteur enfant (utilisé pour l’affichage des dégâts subis par les ennemis) |

Les composants disponibles proviennent des métadonnées et de la chaîne d’héritage de la classe sélectionnée. Par exemple, `childActorComp` est déclaré sur `Enemy`, pas sur `Engine.Actor` natif ; ajouter un composant n’introduit jamais un nouveau champ sur une classe arbitraire.

## Configuration

1. Ouvrez un Blueprint d’acteur pour modifier les valeurs par défaut de classe, ou sélectionnez un acteur placé et ouvrez **Infos acteur** pour les surcharges d’instance.
2. Dans **Composants**, cliquez sur **+** pour ajouter un composant facultatif. Pour modifier les champs d’un composant existant, double-cliquez dessus ou sélectionnez-le et appuyez sur **Espace**.
3. Enregistrez le Blueprint ou le document de carte modifié.

Les Blueprints enfants héritent des valeurs omises et surchargent les valeurs par défaut des ancêtres lorsqu’ils sont explicitement configurés ; les composants facultatifs non définis sans valeur par défaut d’ancêtre sont omis du JSON des nouveaux Blueprints. Les surcharges d’instance de carte ont priorité sur les valeurs par défaut du Blueprint — utilisez le bouton de réinitialisation d’un champ dans **Infos acteur** pour hériter de nouveau, ou **Tout réinitialiser** pour effacer toutes les surcharges de champs de classe sur cette instance.

**Guides et API associés :** [Blueprints, fonctions communes et acteurs](<../Blueprints, fonctions communes et acteurs.md>) · [API des acteurs et composants Engine](<../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#component>) · [Gameplay par défaut : acteurs, ennemis, objets et équipement](<../../Modèles de jeu/Tour magique/Acteurs, ennemis, objets et équipements.md>)