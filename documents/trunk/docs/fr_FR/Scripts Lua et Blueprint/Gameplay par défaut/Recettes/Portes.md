# Portes

Créez des portes de carte qui s’ouvrent avec une clé de l’inventaire ou lorsqu’une variable de jeu nommée atteint un seuil. Les deux workflows s’appuient sur `Source.MapActors.DoorBase.DoorBase`, avec une planche de sprites de porte et des identifiants correspondants dans les données générales Item ou dans les variables de jeu.

`DoorBase` hérite de `tickable = false` et n’active les ticks que pendant l’ouverture ou le retour en arrière. Une fois l’animation d’ouverture terminée, `DoorBase` enregistre son étiquette de placement de carte comme détruite (si elle n’est pas vide), afin que les cartes reconstruites et les sauvegardes chargées gardent la porte ouverte.

## Porte à clé

1. Créez un Blueprint de porte de base partagé, dérivé de `Source.MapActors.DoorBase.DoorBase`, et configurez sa texture, son rectangle source, sa collision et ses valeurs par défaut d’ouverture.
2. Dérivez un Blueprint de porte propre à chaque couleur — par exemple, `BP_Door_Y.json` du Gameplay par défaut hérite de `BP_Door_General` et définit `needKeyID = "KEY_Y"`.
3. Dans `onCollision`, sortez immédiatement si la porte est déjà en cours d’ouverture, puis vérifiez `MeetPlayer`.
4. Lisez `needKeyID`, appelez `GetItemCount` et vérifiez que le nombre est au moins `1`.
5. En cas de succès, appelez le flux de collision parent via `SUPER` et retirez une clé. Laissez la branche d’échec non connectée, ou attachez-y un retour personnalisé.

Le `needKeyID` configuré doit correspondre à la fois au membre de données générales Item et à son Blueprint de ramassage (par exemple `KEY_Y` et `BP_Item_Key_Y.json`).

## Porte conditionnelle

Attachez `Mixins/Doors/ConditionDoor.lua` à un Blueprint `DoorBase` pour interroger en continu `openConditionName` et le comparer à `openConditionVal` :

- Laisser `openConditionName` vide désactive l’interrogation ; désigner une variable non initialisée fait considérer sa valeur de départ comme `0`. Atteindre `openConditionVal` appelle `openDoor`.
- `openConditionName` utilise un sélecteur `InstVar` numérique qui liste les entrées `int` et `float` du gestionnaire de variables de jeu, et `openConditionVal` utilise `InstVarValue` pour correspondre au contrôle numérique de cette variable. Le Gameplay par défaut fournit `MTExample = 0` pour tester ce workflow.

> **Remarque :** les portes n’effectuent pas de transferts de scène — utilisez `Teleporter` pour les déplacements de carte à carte. Renommer une clé ou une variable de jeu exige de mettre à jour manuellement chaque référence de porte enregistrée.
