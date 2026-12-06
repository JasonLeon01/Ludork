# GlobalFunctions.String

`GlobalFunctions.String` fournit des nœuds Blueprint purs pour convertir des valeurs vers et depuis des chaînes et effectuer des opérations de recherche, de remplacement, de découpage, de casse et de sous-chaîne.

**Source des métadonnées :** `Scripts/GlobalFunctions/String_meta.lua`

## String

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `ToString` | `value: any = ""` | `value: string` | Pure. Convertit `value` en chaîne. |
| `GetIntFromStr` | `value: string = "0"` | `value: int` | Pure. Analyse un entier depuis `value`. |
| `GetFloatFromStr` | `value: string = "0"` | `value: float` | Pure. Analyse un flottant depuis `value`. |
| `StringConcat` | `str1: string = ""`, `str2: string = ""` | `value: string` | Pure. Concatène `str1` et `str2`. |
| `StringContains` | `str1: string = ""`, `str2: string = ""` | `value: bool` | Pure. Vérifie si `str1` contient `str2`. |
| `StringLength` | `str1: string = ""` | `value: int` | Pure. Renvoie la longueur de `str1`. |
| `StringFind` | `str1: string = ""`, `str2: string = ""` | `value: int` | Pure. Trouve la position de `str2` dans `str1`. |
| `StringReplace` | `str1: string = ""`, `str2: string = ""`, `str3: string = ""` | `value: string` | Pure. Remplace les occurrences de `str2` dans `str1` par `str3`. |
| `StringSplit` | `str1: string = ""`, `str2: string = ","` | `value: string[]` | Pure. Découpe `str1` avec le séparateur `str2`. |
| `StringSubstring` | `str1: string = ""`, `start: int = 0`, `finish: int = 0` | `value: string` | Pure. Extrait la sous-chaîne entre `start` et `finish`. |
| `StringToLower` | `str1: string = ""` | `value: string` | Pure. Convertit `str1` en minuscules. |
| `StringToUpper` | `str1: string = ""` | `value: string` | Pure. Convertit `str1` en majuscules. |
| `StringStrip` | `str1: string = ""` | `value: string` | Pure. Retire les espaces en début et en fin de `str1`. |
