# Contrat du runtime des Mixins de script

Au runtime, Ludork charge un Mixin de script sous `Mixins.<path-with-dots>` et exige qu’il retourne une table Lua simple, sans métatable. Ce contrat définit les membres de classe générés, les valeurs par défaut des instances, les noms réservés, les appels au parent et le rechargement à chaud.

## Règles de la table

- Chaque clé de la table doit être une chaîne.
- Les entrées de fonction deviennent des méthodes de la classe Blueprint générée.
- Les valeurs non fonctionnelles sont copiées en profondeur dans les valeurs par défaut de la classe et des instances.
- Un membre hérité ne peut pas changer de nature entre champ et fonction.
- Les attributs Blueprint enregistrés ne peuvent pas remplacer une méthode du mixin.

Les noms de membres suivants sont réservés :

```text
__*  init  new  scriptMixin  scriptPath
_GENERATED_CLASS  _graph  _hasImplementationOwner
```

> **Remarque :** comme `init` est réservé, un Mixin de script ne peut pas déclarer de constructeur. Initialisez l’état privé de l’instance dans le callback de cycle de vie du type propriétaire (tel que `onCreate`) et libérez les abonnements ou les ressources dans le callback de démontage correspondant.

## Appels aux méthodes parentes

Appelez `super()` dans une méthode du mixin pour poursuivre la chaîne d’héritage Blueprint et native :

```lua
local Door = {}

function Door:onCollision(other)
    if self.opening then
        return
    end
    super().onCollision(other)
    self:openDoor()
    self.opening = true
end

return Door
```

La classe parente doit fournir chaque propriété et méthode native à laquelle le mixin accède ; référencer un membre manquant lève une erreur.

## Rechargement à chaud

Le [rechargement à chaud Lua](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) s’applique aux Mixins de script actifs : `$r` met à jour les méthodes compatibles sans réexécuter les callbacks de cycle de vie ni écraser les valeurs par défaut et l’état des instances actives. Les changements structurels exigent un redémarrage.

La compilation Lua et l’empaquetage `.ldpak` préservent les chemins des modules de mixin et le comportement de chargement à neuf. Voir [Exécution, débogage et empaquetage](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour les options d’empaquetage.