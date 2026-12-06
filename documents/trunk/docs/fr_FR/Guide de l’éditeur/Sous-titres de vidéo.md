# Sous-titres de vidéo

Créez des pistes de sous-titres chronométrées, monolingues ou multilingues, sous `Data/Subtitles` et attachez-les à la lecture de vidéos en jeu. Créez un document de sous-titres dans l’Explorateur de fichiers sous `Data/Subtitles` (les sous-répertoires sont pris en charge), ou double-cliquez sur un fichier JSON existant pour ouvrir l’Éditeur de sous-titres. Les fichiers de sous-titres suivent les [règles communes d’enregistrement et d’Annuler](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

## Édition des sections

L’Éditeur de sous-titres associe l’aperçu vidéo et sous-titres (en haut à gauche), les propriétés de section (en haut à droite) et une chronologie avec curseur de lecture (en bas). Les sections sont sélectionnées par index de tableau et n’ont ni nom ni ID distinct.

![Éditeur de sous-titres avec aperçu vidéo, commandes de texte multilingue et chronologie](../../../images/editor/subtitle-edit.webp)

- **Édition sur la chronologie :** ajoutez, sélectionnez, supprimez, déplacez ou redimensionnez des sections sur la chronologie, zoomez et faites glisser la tête de lecture pour inspecter les images, ou saisissez des temps de début et de fin exacts en secondes. L’enregistrement trie les sections par temps de début et rejette les temps invalides ou les chevauchements.
- **Mode multilingue :** chaque section dispose d’un basculement multilingue (désactivé par défaut). L’activer déplace le texte existant sous `en_GB` et ajoute des entrées vides pour les autres langues du document ; le désactiver conserve la langue sélectionnée après confirmation de la suppression des autres traductions.
- **Langues partagées :** toutes les sections multilingues partagent une seule liste de langues. Utilisez `+` et `−` sous la liste des langues pour ajouter ou retirer une langue dans tout le document, ou faites un clic droit pour la renommer (les noms doivent être non vides et uniques ; les nouvelles langues démarrent vides).
- **Lignes de texte synchronisées :** chaque langue d’une section conserve le même nombre de lignes (le nombre peut varier d’une section à l’autre). Placez le focus sur une ligne et utilisez `↑`, `↓`, `+` et `−` sous la liste de texte pour réordonner, ajouter ou retirer des lignes dans toutes les langues de la section, tandis que la saisie ne modifie que la langue active. Changer de langue conserve la sélection de ligne ; changer de section sélectionne la première ligne. Les listes de langues ou de texte vides sont autorisées (les actions de texte se désactivent quand aucune langue n’existe).
- **Normalisation à l’ouverture :** au chargement de fichiers existants, l’éditeur unifie les clés de langue et complète les langues manquantes ou les tableaux plus courts avec des chaînes vides pour atteindre la longueur du tableau le plus long de chaque section, en une seule étape non enregistrée et annulable (Annuler restaure le fichier d’origine ; un nouveau remplissage a lieu à la modification de contenu suivante, dans la même étape Annuler).

Voir [Aperçus de sous-titres](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-de-sous-titres>) pour la vidéo de référence, la langue d’aperçu et les paramètres de lecture de session.

## Format des données

Stockez du JSON UTF-8 sous `Data/Subtitles` et référencez-le par un chemin `Data/Subtitles/...json` relatif au projet, sensible à la casse (identique pour les fichiers détachés, `Data.ldpak` et les `.ldc` chiffrés ; les chemins absolus et la traversée de répertoires sont rejetés). Les documents spécifient `type: "subtitle"` et un tableau `sections` :

```json
{
  "type": "subtitle",
  "sections": [
    {
      "startTime": 0.5,
      "endTime": 3.0,
      "content": {
        "en_GB": ["Speaker 1's content", "Speaker 2's content"],
        "zh_CN": ["角色一的内容", "角色二的内容"]
      }
    },
    {
      "startTime": 3.0,
      "endTime": 5.5,
      "content": ["Content shared by all languages"]
    }
  ]
}
```

- **Minutage :** des secondes finies satisfaisant `0 ≤ startTime < endTime` ; actif sur `[startTime, endTime)`. Des sections adjacentes peuvent se toucher sans se chevaucher ; les intervalles vides n’affichent rien, et un tableau `sections` vide est valide.
- **Résolution du contenu :** soit un tableau de chaînes direct, soit un dictionnaire indexé par langue. Les dictionnaires vérifient d’abord la langue active du jeu et ne se replient sur `en_GB` que si cette clé est absente (rien ne s’affiche si aucune des deux n’existe ; un tableau vide explicite n’affiche rien, sans repli).

## Lecture et disposition

Passez le chemin des sous-titres comme quatrième argument facultatif de [Video.PlayVideo](<../Scripts Lua et Blueprint/Fonctions de nœud/Video.md>). Un chemin omis ou vide ne lit que la vidéo ; un chemin non vide doit se charger et se valider sans erreur, sinon une erreur est signalée.

Les sous-titres suivent l’horloge de la vidéo et s’effacent quand la lecture se termine ou est sautée. Le texte est rendu dans la police et la taille par défaut du jeu (remplissage blanc, contour noir), en empilant les entrées du tableau de haut en bas, avec retour à la ligne si nécessaire et centrage horizontal de chaque ligne visuelle.

Le bloc se place en bas du viewport logique avec des marges horizontales de `5%` et une marge inférieure de `3%`, et se réduit uniformément s’il est plus haut que la zone disponible. La lecture au runtime et l’aperçu de l’éditeur partagent une disposition identique.