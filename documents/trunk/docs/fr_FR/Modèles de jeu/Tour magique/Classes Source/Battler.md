# Source.Battler

`Battler` est la classe de base de gameplay Lua de `Enemy` et `Player`. Chaque sous-classe concrète construit un ensemble d’attributs généré à partir des données générales et possède un composant de système de capacités pour les attributs, les capacités, les effets et les étiquettes.

**Source des métadonnées :** `Scripts/Source/Battler_meta.lua`

## État runtime

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `attributes` | `GlobalCore.AttributeSet` | — | Ensemble d’attributs généré actif ; les sous-classes concrètes le restreignent à Enemy ou Player. |
| `_abilitySystemComponent` | `GlobalCore.AbilitySystemComponent` | — | Propriétaire privé des attributs, des capacités, des effets et des étiquettes. |

## API runtime

Les méthodes d’instance omettent le receveur implicite `self` (`Source.Battler`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `attributes: GlobalCore.AttributeSet` | — | Exige un ensemble d’attributs et crée son composant de système de capacités. |
| `getAbilitySystemComponent` | — | `GlobalCore.AbilitySystemComponent` | Retourne le composant de système de capacités actif. |
| `getAttr` | `name: string`, `base?: bool = false` | `number` | Retourne la valeur courante numérique, ou la valeur de base quand `base` vaut `true`. |
| `setAttr` | `name: string`, `value: number` | — | Définit la valeur de base numérique via le système de capacités et recalcule la valeur courante. |
| `addAttr` | `name: string`, `delta: number` | — | Ajoute `delta` à la valeur de base numérique ; les valeurs négatives soustraient. |
| `playAttackAnimationAt` | `scene: Source.Scenes.MapSceneBase`, `targetPosition: sf.Vector2f` | `animation: GlobalCore.Animation?`, `duration: number`, `damageTime: number` | Lance simultanément `animationKey` et `particleKey` au centre de la cellule cible. Renvoie l’animation image par image (ou `nil`), la durée de l’attaque et le délai d’affichage des dégâts, tous deux en secondes. Si les deux clés sont vides, renvoie `nil, 0, 0`. |

`duration` vaut la plus longue des deux durées entre l’affichage de l’animation et [l’émission des particules](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#gamemapbase>). `damageTime` indique l’instant de la première étiquette `dmg` des deux effets dans l’intervalle `[0, duration]`, ou `0` si aucune ne correspond. Par exemple, pour `Wizard`, l’étiquette de `WaterRing` déclenche l’affichage à `0,26` seconde, avant celle de `waterspread` située à environ `0,367` seconde.

L’acteur attaquant transmet le centre de sa cellule comme `sourcePosition`. `SwordSlash` et `Sparks` durent tous deux `0,2` s pour le minutage du combat, déclenchent leur [piste sonore](<../../../Guide de l’éditeur/Particules communes.md#pistes-sonores>) à l’instant `0` et placent l’étiquette `dmg` à 1/15 s :

- **`Skeleton` (`SwordSlash`) :** les arcs rouge sombre `Blade` et `Glow` traversent la cible pendant que `Refraction` déforme la carte en arrière-plan, et l’impact métallique de `SwordSlash.wav` coïncide avec `dmg`.
- **Joueur (`Sparks`) :** `Shockwave` propage sur la carte un anneau en expansion derrière les étincelles, et chaque particule de `Burst` génère une brève braise sur `Embers` à son expiration naturelle. Désactivez `HitSound` dans `Sparks` pour couper `SparksHit.wav`. Voir les [paramètres de lecture unique](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#gamemapbase>) pour un exemple de teinte et d’intensité.

Utilisez `getAttr`, `setAttr` et `addAttr` pour les attributs numériques individuels. `addAttr` lit la valeur de base, de sorte que les modificateurs actifs restent séparés. Ces méthodes appliquent la validation native : les attributs inconnus, les valeurs non finies et les incompatibilités avec le schéma `int` ou `float` généré échouent. Lisez les autres champs directement depuis `attributes`, et utilisez le système de capacités pour les écritures par lots, la persistance, les effets et les écouteurs.