# Ressources et localisation

## Comment activer la lecture vidéo ?

Cochez **Activer la lecture vidéo (FFmpeg)** lors de la création du projet pour ajouter la lecture locale des fichiers MOV et MP4 avec vidéo H.264 et audio AAC (cela augmente la taille du jeu compilé). Voir [Option FFmpeg](<../Premiers pas/Modèles de projet.md#option-ffmpeg>) pour les limites de codecs, la préparation par plateforme et les obligations de distribution.

## Pourquoi une référence de ressource est-elle rompue après le déplacement ou le renommage d’un fichier ?

Renommez ou déplacez les ressources depuis l’éditeur, puis enregistrez. Les renommages externes, ainsi que les références dans le code source ou les références dynamiques, doivent être mis à jour manuellement ; voir [Assets](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#assets>) pour les exigences relatives aux chemins.

Si un conflit de modifications externes survient alors qu’un déplacement n’est pas enregistré, voir [Édition et enregistrement](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

## Pourquoi les traductions modifiées n’apparaissent-elles pas dans le jeu ?

Après avoir modifié `Data/Locale/Locale.xlsx`, exécutez l’extension officielle Locale Tools via **Exporter**, puis redémarrez le jeu. Les chaînes des données générales ne sont pas traduites automatiquement ; affichez-les via `LOC`. Le rechargement à chaud de Lua préserve les tables de langue déjà chargées. Voir [Exportation](<../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md#export>) et [Runtime](<../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md#runtime>).