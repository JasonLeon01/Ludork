# Référence des paramètres de jeu

**Configuration du jeu** édite les clés prises en charge dans la section `Main` de la [configuration de jeu de la plateforme](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>). Cette page documente chaque clé, valeur par défaut, préréglage de qualité et contrainte d’affichage par plateforme utilisés par le Gameplay par défaut. Les libellés d’options sont cités en anglais, comme dans la fenêtre Config du jeu ; l’éditeur affiche en français ceux qu’il propose.

## Clés prises en charge

| Clé | Type | Valeur par défaut et signification |
|---|---|---|
| `language` | chaîne | Clé du catalogue de localisation du jeu (voir [Processus de localisation du jeu](<../../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md>)). |
| `scale` | flottant | Préférence d’échelle d’affichage ; la valeur par défaut `0` sélectionne Fullscreen sur les affichages configurables. |
| `maxrenderscale` | flottant | Échelle de rendu interne maximale ; par défaut `2.0`. Unlimited (`0`) supprime le plafond. |
| `lightingrenderscale` | flottant discret | Échelle de rendu de l’éclairage direct : `0.5`, `0.75` ou `1.0` (par défaut `1.0` ; les valeurs invalides retombent sur `1.0`). |
| `framerate` | entier | Fréquence d’images cible ; par défaut `60`. Unlimited (`0`) supprime le plafond logiciel de présentation. |
| `antialiasinglevel` | entier positif ou nul | Niveau d’anticrénelage multiéchantillon SFML demandé ; par défaut `8`. |
| `verticalsync` | booléen | Active ou désactive la synchronisation verticale. |
| `musicon`, `soundon`, `voiceon` | booléen | Interrupteurs d’activation audio par canal. |
| `musicvolume`, `soundvolume`, `voicevolume` | flottant | Volume par canal borné à `0`–`100`. |

L’éditeur préserve les sections et les clés inconnues. Les valeurs invalides des clés prises en charge retombent sur des valeurs par défaut sûres dans leurs lecteurs respectifs ; vous devriez toutefois corriger le fichier source plutôt que de compter sur ces replis. L’enregistrement écrit les paramètres modifiés ; les nouvelles configurations utilisateur et les clés manquantes adoptent par défaut le préréglage de qualité **High** (`2`, `60`, `8`, `1`) et `scale = 0`, sans écraser les valeurs existantes.

> **Remarque :** seules les clés gérées par vos lecteurs de runtime prennent effet ; ajouter des clés personnalisées au fichier de configuration exige du code de runtime correspondant.

Les indicateurs de projet et d’outillage résident dans `Main.proj`, et non dans les préférences utilisateur modifiables : `Cpp` sélectionne le comportement C++ Source, `ffmpeg` active l’empaquetage vidéo, `IndividualWindow` stocke le mode de lancement préféré de l’éditeur, et `packaging.version` / `packaging.dev` configurent les publications (voir [Version de publication et paquets internes](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#version-de-publication-et-paquets-internes>)).

## Échelle d’affichage, limites de rendu et fréquence d’images

- **Scale (`scale`) :** s’applique immédiatement sur les affichages configurables. Les fenêtres de bureau et les tablettes HarmonyOS en mode fenêtre libre utilisent des valeurs positives pour des tailles de fenêtre fixes et `0` pour le plein écran ; les autres affichages mobiles et WebGL omettent **Scale** (y compris Fullscreen), tandis que **Render Limit** reste disponible. Une configuration nouvellement créée écrit `scale = 0`, tandis qu’une clé manquante n’utilise `0` qu’en mémoire. Les valeurs négatives ou non finies se résolvent en `1`. Voir [Display](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#display>) pour les API de runtime.
- **Filtrage de l’échelle sur bureau et HarmonyOS 2-en-1 :** le démarrage filtre les préréglages positifs (`1`, `1.25`, `1.5`, `1.75`, `2`, `3`, `4`) selon la zone de travail de l’affichage principal, et l’ouverture de la fenêtre Config revérifie l’affichage actuel. Fullscreen (`0`) et les valeurs hors préréglage qui tiennent restent disponibles ; une valeur au-delà de la limite est ramenée au préréglage le plus élevé qui tient (ou à Fullscreen si aucun ne tient) et n’augmente pas automatiquement sur un affichage plus grand. Une requête de taille en échec laisse les choix et la valeur actuelle inchangés.
- **Limites du mode fenêtre libre sur tablette HarmonyOS :** le mode fenêtre libre utilise la plus petite entre la zone disponible de l’affichage et le maximum du Stage. Ce maximum est échantillonné à l’initialisation de l’hôte natif, à l’activation du mode fenêtre libre et au retour au premier plan — déplacer des fenêtres entre affichages en restant au premier plan ne le rééchantillonne pas. Les HarmonyOS 2-en-1 suivent les requêtes d’affichage ordinaires du bureau.
- **Render Limit (`maxrenderscale`) :** plafonne immédiatement le canevas Graphics interne et les cibles de rendu dépendantes sur toutes les plateformes, sans changer les dimensions de la fenêtre, la taille logique du jeu ni `scale`. Mesurée en pixels physiques dessinables par rapport à la taille logique du jeu (densité Retina incluse) ; sur macOS, `scale` contrôle la taille de la fenêtre en points Cocoa tandis qu’Unlimited rend à la pleine résolution dessinable. La fenêtre Config propose `0.5`, `0.75`, `1`, `1.5`, `2`, `3`, `4` et Unlimited (`0`), préserve toute autre valeur finie positive ou nulle et résout les valeurs négatives ou non finies en `2`.
- **Lighting Render Scale (`lightingrenderscale`) :** ajuste la résolution de l’éclairage direct à partir de la prochaine image de carte, sans redimensionner la fenêtre ni le canevas ; les valeurs inférieures à `1.0` sont agrandies avec lissage. Les valeurs manquantes, non finies ou non prises en charge se résolvent en `1.0`. Voir [Graphics](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#graphics>).
- **Frame Rate (`framerate`) :** propose `30`, `60`, `90`, `120` et Unlimited (`0`). **Vertical Sync** peut toujours limiter la cadence en mode Unlimited. Voir [Sémantique de la fréquence d’images](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#sémantique-de-la-fréquence-dimages>) pour la cadence sur WebGL et sur mobile natif, les mises à jour de scène et les pas de temps fixes.
- **Anti-aliasing (`antialiasinglevel`) :** demande un niveau de multiéchantillonnage (`0` désactive le multiéchantillonnage, et les valeurs négatives ou hors plage retombent sur la valeur par défaut de SFML). Le réglage est enregistré immédiatement ; les compilations natives appliquent le niveau pris en charge le plus proche à la prochaine initialisation de l’affichage (généralement au prochain lancement). Sur WebGL, la valeur enregistrée continue de compter dans le préréglage de qualité, mais [le MSAA reste désactivé sur le canevas principal](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#sémantique-de-lanticrénelage>).

## Préréglages de qualité

La fenêtre Config déduit le **Quality Preset** affiché à partir de `(maxrenderscale, framerate, antialiasinglevel, lightingrenderscale)`, dans l’ordre ci-dessous :

| Préréglage | `(maxrenderscale, framerate, antialiasinglevel, lightingrenderscale)` |
|---|---|
| Low | `(0.75, 30, 0, 0.5)` |
| Medium | `(1, 60, 2, 0.75)` |
| High | `(2, 60, 8, 1)` |
| Extra High | `(3, 90, 8, 1)` |
| Original | `(0 (Unlimited), 120, 8, 1)` |

Si les valeurs actives ne correspondent à aucun préréglage, la fenêtre Config ajoute et sélectionne **Custom** (sélectionner Custom n’applique aucun changement) ; dès que les valeurs correspondent de nouveau à un préréglage, la fenêtre Config le sélectionne et retire **Custom**. Les préréglages sont déduits dynamiquement — aucune clé de préréglage n’est enregistrée, et `scale` et `verticalsync` n’y participent pas.