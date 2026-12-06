# Consommables

Créez des fioles de soin et des gemmes qui renforcent les attributs, déclenchées par collision, grâce aux Mixins de script du Gameplay par défaut. Ce workflow exige un Blueprint dérivé de `ConditionalActor` avec la collision activée, un champ numérique correspondant dans l’ensemble d’attributs Player généré et une configuration Audio fournissant une valeur de repli valide.

## Configurer un Blueprint de consommable

1. Créez un Blueprint dérivé de `Source.MapActors.ConditionalActor.ConditionalActor`, activez la collision et activez **ScriptMixin**.
2. Attachez `Consumables/Bottle.lua` (soin) ou `Consumables/Gem.lua` (bonus d’attribut).
3. Configurez `HP_plus` pour une fiole de soin, ou `ATTR_key` et `plus` pour une gemme.
4. Choisissez un son de ramassage dans `getSE`, ou laissez sa valeur par défaut pour utiliser `Audio.getSE` de la configuration Audio.

Lors d’une collision, le flux de ramassage partagé localise le joueur, applique un effet d’ajout `Instant` (`Bottle` modifie `HP` ; `Gem` modifie l’attribut Player `int` ou `float` désigné par `ATTR_key`), enregistre l’acteur de ramassage comme détruit, puis le détruit.

## Exemples de modèles par défaut

- **`BP_Bottle_200.json`** : dérive directement de `Source.MapActors.ConditionalActor.ConditionalActor`, active `scriptMixin`, attache `Consumables/Bottle.lua`, active la collision, définit `HP_plus = 200` et affecte la texture de potion.
- **`BP_Gem_1_1.json`** : attache `Consumables/Gem.lua`, définit `ATTR_key = "ATK"` et `plus = 1`, et affecte la texture de gemme.
- Les deux Blueprints conservent `getSE` à sa valeur par défaut de métadonnées, de sorte que le ramassage au runtime résout `Audio.getSE`.

> **Remarque :** ces Mixins de modèle s’appuient sur les capacités déclarées de leur parent, sur leurs champs de métadonnées et sur les clés de données générales ou de configuration ; adaptez-les ou remplacez-les si votre projet utilise un inventaire ou un modèle d’attributs personnalisé.
