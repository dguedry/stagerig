# Manuel d'utilisation de StageRig

StageRig est un hôte de plugins pour le concert, sous Linux : il fait tourner
vos plugins d'instruments et d'effets sur scène. Vos claviers jouent des
instruments ; un micro, une guitare ou un synthé matériel branché dans
l'interface audio passe par des effets. Vous construisez un son pour chacun de
vos besoins, et vous changez de son depuis le clavier, un footswitch ou une
tablette pendant que vous jouez.

Ce manuel couvre l'usage de tous les jours. Pour compiler depuis les sources et
savoir comment le son fonctionne à l'intérieur, voyez le [README](../README.md).

- [L'idée en une minute](#lidée-en-une-minute)
- [Quel ordinateur il vous faut](#quel-ordinateur-il-vous-faut)
- [Premier lancement](#premier-lancement)
- [La fenêtre principale](#la-fenêtre-principale)
- [Entrées : claviers et audio](#entrées--claviers-et-audio)
  - [Entrées audio](#entrées-audio)
  - [L'accordeur](#laccordeur)
- [Sons](#sons)
  - [Trouver un son](#trouver-un-son)
  - [Trouver un plugin, et plugins favoris](#trouver-un-plugin-et-plugins-favoris)
  - [Sons prêts](#sons-prêts)
  - [Grouper les sons](#grouper-les-sons)
- [Les instruments d'un son](#les-instruments-dun-son)
  - [Une section à partir d'un accord](#une-section-à-partir-dun-accord)
  - [Répartir par canal](#répartir-par-canal)
  - [Appareils MIDI](#appareils-midi)
  - [La chaîne MIDI d'un instrument](#la-chaîne-midi-dun-instrument)
- [Splits et superpositions](#splits-et-superpositions)
- [Effets](#effets)
  - [Effets d'entrée : les mêmes quel que soit le son](#effets-dentrée--les-mêmes-quel-que-soit-le-son)
    - [Effets partagés : une réverb pour tous les sons](#effets-partagés--une-réverb-pour-tous-les-sons)
- [Assignations MIDI : boutons et pédales](#assignations-midi--boutons-et-pédales)
- [Claviers : boutons rotatifs, touches de commande, écrans et lumières](#claviers--boutons-rotatifs-touches-de-commande-écrans-et-lumières)
- [Sorties et effets master](#sorties-et-effets-master)
  - [Plus de sorties qu'une seule interface n'en a](#plus-de-sorties-quune-seule-interface-nen-a)
  - [La table de mixage](#la-table-de-mixage)
- [Morceaux et set lists](#morceaux-et-set-lists)
  - [Créer un morceau](#créer-un-morceau)
  - [Créer une set list](#créer-une-set-list)
  - [Jouer une set list](#jouer-une-set-list)
  - [Les parties : les étapes d'un morceau](#les-parties--les-étapes-dun-morceau)
  - [Ce que change un changement de programme](#ce-que-change-un-changement-de-programme)
- [Les partitions sur le pupitre](#les-partitions-sur-le-pupitre)
- [Pistes d'accompagnement](#pistes-daccompagnement)
  - [Fichiers audio](#fichiers-audio)
  - [Fichiers MIDI](#fichiers-midi)
  - [Le son de l'entrée Piste d'accompagnement](#le-son-de-lentrée-piste-daccompagnement)
  - [Les parties sur la ligne de temps, et les vamps](#les-parties-sur-la-ligne-de-temps-et-les-vamps)
  - [Quand un changement de partie prend effet](#quand-un-changement-de-partie-prend-effet)
  - [La jouer](#la-jouer)
- [Lire l'affichage de scène](#lire-laffichage-de-scène)
- [La tablette](#la-tablette)
  - [Set list](#set-list)
  - [L'onglet Sons](#longlet-sons)
  - [L'onglet Mixage](#longlet-mixage)
  - [Afficher la fenêtre d'un plugin](#afficher-la-fenêtre-dun-plugin)
  - [Si la tablette n'arrive pas à se connecter](#si-la-tablette-narrive-pas-à-se-connecter)
  - [Quand la salle n'a pas de wifi utilisable](#quand-la-salle-na-pas-de-wifi-utilisable)
  - [L'ajouter à l'écran d'accueil](#lajouter-à-lécran-daccueil)
- [Tempo](#tempo)
- [Imprimer la liste des sons](#imprimer-la-liste-des-sons)
- [Le clavier à l'écran](#le-clavier-à-lécran)
- [Réglages audio et latence](#réglages-audio-et-latence)
- [Enregistrer votre configuration](#enregistrer-votre-configuration)
- [Jouer en concert](#jouer-en-concert)
- [Quand quelque chose lâche sur scène](#quand-quelque-chose-lâche-sur-scène)
- [Combien de temps prend le chargement](#combien-de-temps-prend-le-chargement)
- [Formats de plugins](#formats-de-plugins)
- [De bons plugins gratuits pour commencer](#de-bons-plugins-gratuits-pour-commencer)
- [Instruments échantillonnés gratuits](#instruments-échantillonnés-gratuits)
- [Des sons gratuits des grands éditeurs](#des-sons-gratuits-des-grands-éditeurs)
- [Plugins Windows](#plugins-windows)
- [Quand quelque chose ne va pas](#quand-quelque-chose-ne-va-pas)
- [Les fichiers qu'utilise StageRig](#les-fichiers-quutilise-stagerig)
- [Aide-mémoire clavier et souris](#aide-mémoire-clavier-et-souris)
- [Annexe : si vous connaissez Ableton Live](#annexe--si-vous-connaissez-ableton-live)

## L'idée en une minute

Une **entrée** est l'endroit d'où viennent les notes ou le son, et il y en a
trois sortes :

- un **clavier** -- un appareil MIDI, ou un de ses canaux MIDI -- qui joue des
  instruments ;
- une **entrée audio** -- un ou deux des canaux d'entrée de l'interface audio :
  un micro, une guitare, un synthé matériel -- qui passe par des effets ;
- la **Piste d'accompagnement** -- les fichiers MIDI des morceaux, qui jouent
  des instruments exactement comme le ferait un clavier. Elle apparaît quand
  vous ajoutez le premier fichier MIDI.

Chaque entrée contient **128 sons**. Sur un clavier, un son est un patch de
votre concert, numéroté comme son changement de programme : un ou plusieurs
**instruments**, chacun avec sa zone de clavier, sa plage de vélocité, sa
transposition, son niveau, son panoramique et ses effets. Un instrument est un
plugin, un appareil MIDI (un synthé matériel, un contrôleur de lumières), le
lecteur General MIDI intégré, ou le son d'un autre clavier. Sur une entrée
audio, un son est une suite d'**effets** avec un niveau d'entrée -- la voix
sans effet, la voix avec la longue réverbération, le vocodeur.

Vous changez de son avec les boutons de patch du clavier lui-même (un
changement de programme MIDI), un footswitch, un clic sur l'ordinateur, ou un
toucher sur la tablette. Chaque entrée change indépendamment : la main gauche
peut rester sur une basse pendant que la droite passe d'un son solo à l'autre,
et la voix peut prendre sa réverbération de ballade sans toucher ni à l'une ni
à l'autre. Un **morceau** choisit le son de toutes les entrées d'un coup, avec
son tempo, et peut amener une piste d'accompagnement ; une **set list**, ce
sont les morceaux dans l'ordre.

```
Clavier   ──> Entrée "Upper" (can. 1)  ──> Programme 007 "Solo"    ──> Synthé solo   C4-C8
                                                                   └─> Nappe cordes  C4-C8, jeu doux seulement
Clavier   ──> Entrée "Lower" (can. 2)  ──> Programme 002 "Basse"   ──> Basse élec.   C0-B3
Micro     ──> Entrée "Chant" (entr. 1) ──> Programme 004 "Ballade" ──> EQ ──> Réverb à plaque
Fich. MIDI ─> Entrée "Piste d'accomp." ──> Programme "Oye Como Va" ──> Lecteur General MIDI (batterie, basse)
                                                                   └─> Upper: Big Strings (la partie de cordes, canal 5)
```

Chaque entrée arrive sur une **sortie** -- une paire de canaux de sortie de
l'interface -- avec ses propres effets master et son volume, si bien que les
claviers et la voix peuvent aller à la console sur des canaux séparés.

Tout ce qui est ici -- entrées, sons, morceaux, set lists, et les réglages
propres à chaque plugin -- tient dans un seul fichier, la **configuration**
(`*.stagerig.json`). **Enregistrer sous...** lui donne un nom.

S'il fallait le dire en une phrase : *un son, c'est ce que joue un clavier --
des instruments et des effets ; un morceau, c'est le son sur lequel se trouve
chaque clavier, en parties qui peuvent les changer ; une set list, ce sont les
morceaux dans l'ordre.* Si vous connaissez Ableton Live, l'[annexe](#annexe--si-vous-connaissez-ableton-live)
fait correspondre ses mots à ceux-ci.

## Quel ordinateur il vous faut

Il vous faut un PC avec un processeur Intel ou AMD 64 bits (x86-64). Les
ordinateurs à processeur ARM, comme les Mac à puce Apple, les portables
Snapdragon et le Raspberry Pi, ne font pas tourner les paquets de StageRig.

Le mixage demande très peu ; ce sont les instruments que vous chargez qui
décident. Le tableau montre une seule installation qui grandit : chaque étape
comprend tout ce qui est au-dessus. Descendez jusqu'à la dernière chose que
vous utilisez et lisez cette ligne.

| Votre installation, étape par étape | Ce que cela ajoute | Mémoire utilisée | Ordinateur à acheter |
|---|---|---|---|
| **1. Le système et StageRig** | 2,3 Go | 2,3 Go | 2 cœurs, 4 Go de mémoire |
| **2. + Un groupe de 5 musiciens**, avec des effets et un mix de retour chacun | 0,2 Go | 2,5 Go | 4 cœurs, 8 Go de mémoire |
| **3. + 10 sons de la bibliothèque StageRig** (pianos, orgues, cordes, etc.) | 2 Go | 4,5 Go | 4 cœurs, 8 Go de mémoire |
| **4. + 10 synthés Windows** | 4 Go | 8,5 Go | 6 cœurs, 16 Go de mémoire |
| **5. + 10 gros instruments échantillonnés**, ceux aux énormes banques de sons | 12,5 Go | 21 Go | 8 cœurs, 32 Go de mémoire, SSD de 1 To |

Vous n'utilisez pas l'une des étapes ? Retirez ce qu'elle ajoute.

Ce sont des estimations. Les plugins varient beaucoup : vérifiez ceux que vous
utilisez le plus.

Chaque mix de retour stéréo demande aussi deux sorties sur votre interface
audio. Laissez un ordinateur portable branché pendant que vous jouez : sur
batterie, il ralentit.

## Premier lancement

1. Démarrez StageRig. Il s'ouvre avec deux entrées vides, **Upper** et
   **Lower**, et le panneau des morceaux à gauche.
2. Ouvrez **Audio...** et choisissez votre sortie. StageRig prend par défaut
   le type de périphérique JACK à 48 kHz. Sur la plupart des bureaux Linux
   actuels, le système de son est PipeWire, qui parle JACK, et c'est la voie
   qui a la plus faible latence. Voyez
   [Réglages audio et latence](#réglages-audio-et-latence).
3. Ouvrez **Plugins...** et appuyez sur **Scanner VST3**, **Scanner LV2**,
   **Scanner LADSPA** ou **Scanner CLAP** -- ce sont les formats dans lesquels
   existent les plugins Linux ; la page de téléchargement d'un plugin dit lequel
   il propose. **Scanner un dossier...** cherche dans un dossier à vous. La
   recherche se fait en arrière-plan ; vous pouvez fermer la fenêtre et
   continuer à travailler (les recherches encore en attente se poursuivent
   aussi), et un plugin qui plante pendant qu'on l'examine ne peut pas
   entraîner la recherche avec lui. Pas encore de plugins ? Voyez
   [De bons plugins gratuits pour commencer](#de-bons-plugins-gratuits-pour-commencer).
4. Sélectionnez **Upper** à gauche, choisissez son **Appareil MIDI** et son
   **Canal**.
5. Cliquez sur le son **000** dans la liste du milieu et appuyez sur
   **+ Ajouter un instrument... ▸ Son prêt** pour un son tout fait (voyez
   [Sons prêts](#sons-prêts)), ou **▸ Plugin d'instrument** pour en
   construire un vous-même ; donnez un nom au son.
6. Jouez. Appuyez sur **Enregistrer sous...** quand la configuration mérite
   d'être gardée.

**Aide**, dans la barre d'outils, ouvre ce manuel dans StageRig : la réponse à
« pourquoi la tablette ne se connecte-t-elle pas » est ainsi à portée de main
sur scène, sans chercher un navigateur. La liste de gauche mène à une section,
et le champ de recherche ne garde que les sections qui répondent à ce que vous
avez tapé. **Vidéos (en anglais)**, sous la liste, ouvre les douze courtes
vidéos sur YouTube, dans l'ordre, d'un premier son à un concert complet avec
groupe ; le manuel lui-même n'a besoin d'aucune connexion. Pour en copier un
morceau, cliquez sur un paragraphe, une étape ou une commande (glissez, ou
Maj-clic, pour en prendre plusieurs) et appuyez sur Ctrl+C, ou faites un clic
droit pour **Copier**, **Copier toute cette section** et **Tout sélectionner**
(Ctrl+A).

## La fenêtre principale

| Zone | Ce qu'elle fait |
|---|---|
| **Barre d'outils** (en haut) | **Nouveau**, **Ouvrir...**, **Enregistrer**, **Enregistrer sous...**, **Tablette**, **Aide**, **Audio...**, **Plugins...**, **Options**, le niveau **Sortie**, le tempo et **Tap**, **Traîne** avec sa barre de secondes, les boutons à bascule **Morceaux**, **Concert**, **Scène** et **Clavier**, **PANIQUE**. |
| **Morceaux** (tout à gauche, affiché par défaut) | Tous les morceaux en haut, l'ordre de passage de la set list choisie en dessous, et la **Lecture** de la piste d'accompagnement. |
| **Entrées** (à gauche) | Vos claviers et vos entrées audio. Sélectionnez-en une pour modifier ses sons ; son nom, son appareil, son canal et ses réglages de changement de programme sont sous la liste. |
| **Sons** (au milieu) | Les 128 sons de l'entrée sélectionnée. Un clic sur un son l'active. Le champ du nom, celui du groupe, **Copier**, **Coller**, **Déplacer...** et **Effacer** sont en dessous. |
| **Instruments** (à droite, en haut) | Les instruments du son actuel, chacun avec ses commandes, sa chaîne MIDI et ses effets, puis **EFFETS SUR L'ENSEMBLE DU SON** et **EFFETS PARTAGÉS**. |
| **Contrôles** (à droite, en bas) | Trois onglets. **Ce son** : les boutons et pédales assignés aux paramètres des plugins dans ce son, avec l'apprentissage et les suggestions. **Partout, et chaque clavier** : tous les rôles des pédales et des interrupteurs, et les boutons rotatifs de chaque clavier. **Appris** : tout ce que l'on a donné à faire à une commande. |
| **Clavier** (en bas, facultatif) | Un clavier à l'écran pour essayer des sons sans contrôleur. |
| **Barre d'état** | Le fichier actuel, le processeur, la fréquence d'échantillonnage, la taille du tampon et la latence, et des avertissements comme *N coupures* (un plugin a répondu en retard), *N sous-alimentations* (l'interface audio s'est trouvée à sec : un clic ou un trou) ou *horloge tenue par une autre application*. Si l'un des deux compteurs grimpe, le tampon est trop petit pour le son : augmentez-le d'un cran dans **Audio...**. |

**Nouveau** commence une configuration vide, et demande d'abord si l'actuelle a
des changements non enregistrés. **Ouvrir...** ouvre un fichier de
configuration.

Une configuration vide montre **Trois étapes jusqu'à votre premier son** à la
place des instruments : choisir par où sort le son, dire quel clavier vous jouez
(ou jouer les touches à l'écran), et choisir un son. Chaque étape est cochée une
fois faite, et les étapes disparaissent avec le premier son.

**Options** ouvre une fenêtre avec les choses qu'on règle une fois pour toutes,
en cinq onglets. Chaque ligne est un bouton ou une case à cocher, avec à côté
une phrase qui dit ce qu'elle fait : il n'y a donc rien à aller chercher ;
chacune est expliquée plus bas, là où elle compte.

| Onglet | Ce qu'il contient |
| --- | --- |
| **Sons et plugins** (il s'ouvre ici) | **Télécharger des sons et des plugins...** (les sons et plugins gratuits de StageRig), **Plugins Windows...** (installe ou ouvre VST Environment), **Ouvrir la démo**, **Me prévenir quand StageRig Sounds a de nouveaux sons** ; vos propres bibliothèques d'échantillons (**Ajouter un fichier .zip...**, **Ajouter un dossier...**, **Retirer** pour chacune) ; **Plugins...** ; la soundfont du lecteur General MIDI (**Choisir une soundfont...**) |
| **Entrées** | **Vos claviers...**, **Pédales et boutons...**, **Moniteur MIDI...**, **Rechercher les appareils MIDI** ; comment les sons changent : **Laisser sonner les notes tenues lors d'un changement de programme**, ce que choisit un **Changement de programme** (un son, la partie ou le morceau), **Libérer de la mémoire** |
| **Audio et synchro** | **Interface audio...**, **Sorties et effets master...**, **Mixage...**, **Effets partagés...**, l'horloge MIDI vers chaque appareil MIDI, **Suivre une horloge MIDI**, **Ableton Link** |
| **Le concert** | **Vérification avant concert...**, **Imprimer la liste des sons...**, **Enregistrer le concert** |
| **StageRig** | **Démarrer StageRig au démarrage de l'ordinateur**, **Taille**, **Langue**, **Couleurs**, **Chercher les mises à jour une fois par jour** |

**Ouvrir la démo** ouvre une set list de morceaux faits avec les sons gratuits,
à jouer et à démonter ; il lui faut d'abord les plugins gratuits (**Télécharger
des sons et des plugins...**). Ce que vous avez d'ouvert est enregistré avant de
disparaître : une configuration qui a un fichier, dans son fichier ; une
configuration jamais enregistrée, sous le nom *Before the demo <date>* à côté
des réglages de StageRig. La démo est à chaque fois une copie neuve, *StageRig
Demo* dans le même dossier, et elle prend le clavier qui est branché, quel
qu'il soit.

Appuyer de nouveau sur **Options** ramène la fenêtre devant ; Échap la ferme, et
elle s'ouvre sur le dernier onglet que vous avez utilisé.

Les sons prêts viennent des packs de sons, du pack de plugins gratuits (les
siens, faits avec les plugins qu'il contient, dans son dossier `Sounds`) et de
**My sounds**, à côté des réglages.

**Options ▸ Sons et plugins ▸ Plugins Windows...** mène aux plugins faits pour
Windows -- Kontakt, Pianoteq, Arturia, la plupart des instruments du commerce.
Ils tournent grâce à [VST Environment](https://github.com/dguedry/vstenv)
(vstenv), une application gratuite à part, qui installe chacun avec
l'installateur de son éditeur et fait le pont. Le bouton installe VST
Environment la première fois (environ un gigaoctet ; StageRig continue de
fonctionner) et l'ouvre ensuite. Tout ce qu'il installe apparaît de lui-même
dans StageRig un instant plus tard, prêt à être ajouté ; la ligne d'état le dit.
Voyez *Plugins Windows*.

**Options ▸ Sons et plugins ▸ Télécharger des sons et des plugins...**, c'est
StageRig Sounds : les pianos échantillonnés, les pianos électriques, le groupe,
la batterie, l'orchestre et le chœur, les orgues, les instruments du monde et
les percussions à main, et un ensemble de synthés et d'effets gratuits (Surge
XT, Dexed, OB-Xf, un Juno, un orgue à tuyaux, des pianos modélisés, setBfree,
Dragonfly et d'autres), chacun sous forme de pack à cocher, avec sa taille et
l'indication qu'il est installé, à jour ou dépassé. **Télécharger** les récupère
dans votre dossier personnel et montre l'avancement. Inutile d'attendre : **Continuer en
arrière-plan** ferme la fenêtre et le téléchargement continue, assez discrètement
pour continuer à jouer (mais pas pendant un concert) ; la ligne en bas de StageRig
indique où il en est, et la même entrée de menu le montre de nouveau, avec
**Arrêter**. Un téléchargement arrêté, ou en cours à la fermeture de StageRig,
continue la fois suivante avec les packs qui ne sont pas encore terminés. La première fois que StageRig démarre sans
aucun d'eux, il pose la question, avec **Pas maintenant** et **Ne plus
demander**. Quand StageRig Sounds a des packs nouveaux ou mis à jour, un bouton
**Nouveaux sons** apparaît en bas de la fenêtre, une fois par version : il ouvre
la même liste avec ceux-là cochés. StageRig lit la liste des packs de la version
une fois par lancement, puis chaque jour, et n'envoie rien ; **Options ▸ Sons et
plugins ▸ Me prévenir quand StageRig Sounds a de nouveaux sons** permet de
l'arrêter. Les mêmes packs existent sous forme du paquet stagerig-sounds, pour
tous les utilisateurs de l'ordinateur (voyez *Installer*) ; StageRig trouve les
uns comme les autres. Les plugins gratuits sont cherchés en premier : un son
enregistré avec l'un d'eux joue donc avec cette copie, même là où la
distribution a la sienne.

**Options ▸ StageRig ▸ Chercher les mises à jour une fois par jour** est actif
tant que vous ne le désactivez pas ; la ligne d'état le dit une fois, avant la
première vérification. StageRig regarde une fois par jour, et quand une version
plus récente est sortie, un bouton en bas de la fenêtre le signale. Appuyez
dessus et StageRig propose d'installer la nouvelle version avec l'installateur
de logiciels de l'ordinateur, qui demande votre mot de passe ; pendant ce temps
StageRig continue de jouer et, une fois l'installation finie, il demande s'il
faut redémarrer maintenant ou plus tard (votre configuration revient telle
quelle). Rien n'est installé tant que vous n'avez pas appuyé sur ce bouton : la
mise à jour reste une chose que vous faites après le concert. Là où StageRig ne
vient pas de son dépôt de paquets (voyez *Installer*), et sous Arch, le bouton
ouvre à la place la page de téléchargement.
La vérification envoie la version, « linux », le nom de la distribution
(*ubuntu*, *fedora*), lesquels des packs StageRig Sounds sont installés
(*pianos*, *orchestra*) et un nombre aléatoire créé une seule fois pour cet
ordinateur, rien d'autre : ni nom, ni configurations, ni autres plugins ou
sons. Le serveur de la bibliothèque garde pour chaque jour une copie brouillée
de ce nombre ; c'est ainsi que StageRig sait combien de personnes jouent avec
et quels packs elles utilisent.
Quand le serveur est injoignable, c'est GitHub qui répond, et rien n'est
compté.

**Options ▸ StageRig ▸ Taille** dessine tout en plus grand ou en plus petit : les
mots, les boutons, les listes, dans toutes les fenêtres de StageRig à la fois.
Choisissez 110 %, 125 %, 150 % ou plus quand l'écran est loin de vous, ou 75 % pour
en faire tenir plus sur un petit écran ; 100 % est
la taille pour laquelle il a été conçu. Seules les tailles pour lesquelles votre
écran a la place sont proposées, si bien que les boutons de la fenêtre ne se
retrouvent jamais hors de l'écran, et une fenêtre qui serait plus haute que
l'écran y est ramenée. Plus grand veut dire qu'il en tient moins : à 150 %, un
écran de 1920 x 1080 contient ce qu'un écran de 1280 x 720 contient à 100 %.
Les fenêtres des plugins appartiennent aux plugins et gardent leur taille. Le
choix est mémorisé.

**Options ▸ StageRig ▸ Langue** est la langue des fenêtres de StageRig et de la
tablette : **Automatique** (celle de l'ordinateur, quand StageRig l'a),
**English**, **Français** ou **Deutsch**. Elle s'applique aussitôt,
dans ce manuel aussi, et ce qui joue continue. Une partition ou des notes pas
encore enregistrées font d'abord l'objet d'une question. Pour aider à traduire,
ou corriger un mot mal choisi, voyez `Translations/README.md` dans les sources de
StageRig.

**Options ▸ StageRig ▸ Démarrer StageRig au démarrage de l'ordinateur** fait de
l'ordinateur un instrument qu'on allume : StageRig s'ouvre tout seul dès que
votre session est ouverte, avec la configuration que vous aviez. Si l'ordinateur
demande d'abord un mot de passe, activez l'*ouverture de session automatique*
dans les réglages du système (en général sous **Utilisateurs**), et il ne reste
plus que le bouton d'alimentation. Décochez pour revenir en arrière ; c'est un
petit fichier dans `~/.config/autostart`, la manière dont les bureaux Linux
lancent des choses à l'ouverture de session, et il ne demande pas de mot de
passe administrateur.

**Options ▸ StageRig ▸ Couleurs** choisit l'allure de StageRig : **Calme**
(presque noir, bleu doux, de l'ambre seulement sur ce qui joue en ce moment),
**Vif** (bleu profond et ambre éclatant, comme sur l'image de StageRig) ou
**Classique** (simple gris foncé avec un seul bleu). Les fenêtres changent
aussitôt ; la tablette prend les nouvelles couleurs la prochaine fois que sa
page est ouverte.

Le démarrage est simple : StageRig revient sur le même morceau, la même partie,
les mêmes sons, le même tempo, la même entrée choisie et la même page de
boutons, dans la même fenêtre, et un clavier allumé tard ou rebranché est
retrouvé tout seul et nommé dans la barre d'état ; **Rechercher les appareils
MIDI** n'est qu'un recours. Une piste d'accompagnement revient armée, jamais en
marche. [Le guide de démarrage](BOOT_PLAYBOOK.md) contient la liste complète des
vérifications.

Où se règle une commande, en une ligne : toutes les pédales, molettes, boutons
rotatifs et interrupteurs sont dans le panneau **CONTRÔLES**, sous les
instruments. Son onglet **Ce son**, c'est une pédale, une molette ou un curseur
qui bouge un paramètre de plugin dans ce son (une assignation MIDI) ; son onglet
**Partout, et chaque clavier**, ce sont les rôles de l'installation entière --
la set list, la piste, le tempo, la boucle, le volume d'une sortie -- et, sous
le nom de chaque clavier, ses sons, ses pages de boutons et, sur un clavier MIDI
simple, ses boutons rotatifs. Ce que les huit boutons du clavier tournent sur un
instrument, c'est son bouton **Boutons physiques**. Quels claviers sont connectés et
comment StageRig parle à chacun, c'est **Vos claviers**.

**Sortie**, à côté du tempo, est le niveau qui part de la première sortie, après
ses effets et son niveau, dans toutes les vues : vert jusqu'à -12 dB, ambre
jusqu'à -3 dB, rouge au-dessus, et le repère au bout reste allumé un instant
après une saturation. Le niveau lui-même se règle dans **Options ▸ Audio et
synchro ▸ Sorties et effets master...**. Dans une fenêtre étroite, où la barre
d'outils n'a pas la place, il n'est pas affiché.
**Options ▸ Audio et synchro ▸ Afficher le niveau de la sortie dans la barre
d'outils** le masque.
La tablette montre le même niveau sous forme de deux traits fins le long du bas
de sa barre du haut, rouges un instant après une saturation ; touchez-y le nom
de la configuration et décochez **Afficher le niveau de la sortie dans la barre
du haut** pour le masquer sur cette tablette.

**Traîne** est le nombre de secondes pendant lesquelles le son précédent
continue de sonner après un changement de programme, pour que les relâchements
et les réverbérations s'éteignent au lieu d'être coupés. Faites glisser la barre
à côté du mot, de 0 à 20 secondes par pas d'une demi-seconde ; quatre secondes
sont une bonne valeur de départ.

**PANIQUE** envoie « all notes off » à tous les instruments et appareils MIDI, et
arrête la piste d'accompagnement. Servez-vous-en si une note reste bloquée, ou
quand un morceau doit s'arrêter tout de suite -- le PANIQUE de la tablette fait
la même chose.

Sous la barre d'outils, une ligne dit où en est le concert : la set list et où
l'on en est dedans, le morceau, sa partie, et le son sur lequel se trouve chaque
entrée (ou *Aucun morceau en cours*).

Les volets sont séparés par de minces séparateurs (trois points dans
l'intervalle). Faites-en glisser un pour donner plus de place à un volet ; les
largeurs sont mémorisées. Faire glisser le séparateur des morceaux bien au-delà
de sa largeur minimale masque le panneau Morceaux ; le bouton **Morceaux** de la
barre d'outils le ramène. Une fenêtre étroite resserre les volets pour un temps
et les étale de nouveau quand elle s'agrandit.

## Entrées : claviers et audio

*En vidéo :* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) ajoute des pads, des
pédales et un footswitch à une entrée.

Une entrée est, le plus souvent, un clavier. **+ Ajouter**, sous la liste,
propose **Clavier (MIDI)** et **Entrée audio (micro, guitare, synthé
matériel)**.

Les sons d'une entrée audio sont des effets -- il n'y a pas d'instrument à
charger, l'instrument, c'est le signal -- et pour tout le reste c'est une entrée
comme les autres : elle a 128 sons, elle en change depuis un footswitch, un
morceau ou la tablette, ses effets acceptent des assignations MIDI, et un
changement de programme laisse les effets sortants s'éteindre le temps de la
traîne. Voyez *Entrées audio* plus bas.

Les fichiers MIDI des morceaux jouent dans une entrée à eux, la **Piste
d'accompagnement**, que StageRig crée quand le premier fichier MIDI est ajouté à
un morceau. Elle n'a ni appareil ni canal, et rien que vous ayez à régler : elle
n'a donc pas de ligne dans la liste. Ce qui joue chaque partie d'un fichier se
choisit dans la fenêtre **Parties et piste d'accompagnement...** du morceau
(voyez *Fichiers MIDI* sous *Pistes d'accompagnement*). **+ Ajouter ▸ Afficher
ici les instruments de la piste d'accompagnement** lui donne une ligne, pour les
quelques choses que cette fenêtre n'a pas.

Chaque entrée de clavier a, sous la liste :

- **Nom** -- comment l'entrée s'appelle partout : dans les morceaux, sur la
  tablette, sur la liste imprimée. Tapez-le dans le champ.
- **Appareil MIDI** -- n'importe quel appareil MIDI que le système voit (USB ou
  DIN). **Le trouver : jouez une touche...**, en dessous, trouve le clavier pour
  vous : appuyez dessus, puis jouez n'importe quelle touche dans les vingt
  secondes, et l'appareil d'où est venue la note est choisi (cliquez de nouveau
  sur le bouton pour arrêter l'écoute). Servez-vous-en quand un clavier apparaît
  comme plusieurs appareils (un Studiologic SL sous *SL CTRL*, *SL DAW* et *SL
  LINK*) : un seul d'entre eux porte les touches.
  Un clavier branché après le démarrage est pris en compte tout seul. Un
  appareil est connu par son nom : si un appareil enregistré manque, la liste
  l'affiche donc comme *(disconnected)* -- même quand un autre clavier a pris
  entre-temps sa place dans le système -- et l'entrée se reconnecte à son
  retour. Pour jouer d'un autre clavier sur cette entrée, choisissez-le dans la
  liste.
- **Ajouter un contrôleur...** -- d'autres appareils MIDI qui vont avec ce
  clavier : un boîtier de pads ou de boutons (un Akai LPD8, un Korg nanoKONTROL),
  un footswitch MIDI. Cochez chacun dans la liste. Ce qu'ils envoient arrive
  comme si le clavier l'avait envoyé, ramené sur le canal du clavier quel que
  soit celui sur lequel le boîtier est réglé, si bien que tout ce qui écoute le
  clavier les écoute aussi : **Apprendre MIDI** dans les assignations, les
  boutons associés dans le panneau Contrôles, les rôles des pédales (morceau
  suivant, son suivant, taper le tempo) et le changement de son. Les pads d'un
  boîtier jouent des notes comme des touches. Ses changements de programme sont
  eux aussi ramenés sur le canal du clavier -- sauf si **Sur canal** nomme un
  canal ou dit *N'importe quel canal* : ils gardent alors le canal sur lequel le
  boîtier les envoie, et **Sur canal** *C 2* ne prend que les changements de
  programme que le boîtier envoie sur le canal 2. Le bouton les nomme ensuite
  (**Aussi : LPD8**) ; celui qui n'est pas branché est marqué *débranché* et
  revient dans le jeu quand il l'est. Décochez-le dans la même liste pour
  l'enlever.
- **Canal** -- **Tous les canaux** prend tout ce que l'appareil envoie, ou
  choisissez-en un. Deux entrées peuvent partager un même clavier physique en
  prenant des canaux différents ; c'est ainsi qu'un seul contrôleur pilote à la
  fois un son de main gauche et un son de main droite.
- **Répondre aux changements de programme** -- décochez pour une entrée dont
  vous ne voulez changer les sons qu'à la main. Un changement de programme qui
  passe choisit le son de cette entrée portant ce numéro ou -- quand
  **Changement de programme : la partie** ou **le morceau** est choisi sous
  **Options > Entrées** -- la partie du morceau en cours ou le morceau de la set
  list (voyez *Ce que change un changement de programme*).
- **Sur canal** -- le canal sur lequel arrivent les messages de changement de
  programme de cette entrée. *Comme les notes* est la valeur par défaut et
  convient à la plupart des claviers. Certaines workstations envoient les
  changements de programme sur un canal fixe et non sur celui où elles jouent :
  un Roland Jupiter-50 envoie ses changements de registration sur le canal 16
  alors que ses parties jouent sur les canaux 1, 3 et 4 ; **Sur canal** *C 16*
  permet donc à ses boutons de façade de choisir les sons de StageRig.
  *N'importe quel canal* accepte les changements de son venus de n'importe où
  sur ce port MIDI : le réglage à essayer quand ils ne passent pas et que vous
  ne savez pas ce que le clavier envoie.
  Un canal nommé vaut aussi pour les contrôleurs ajoutés au clavier : seuls
  passent les changements de programme qu'ils envoient sur ce canal.
- **Masquer dans Scène, Concert et sur la tablette** -- pour une entrée qui n'a
  rien à lire ni à tourner sur scène : une entrée qui ne fait que transmettre
  des changements de programme à un pédalier ou à un switcher, par exemple. Elle
  fonctionne exactement comme avant ; elle est seulement absente des vues Scène
  et Concert, de la ligne en haut de la fenêtre et de la tablette. La liste des
  entrées la marque *pas sur scène*.
- **Couper ses notes** (une entrée de clavier) -- les notes du clavier ne sont
  pas jouées, pour les moments où vous utilisez les sons du clavier lui-même et
  ne voulez pas ceux de StageRig dessous. Ce qu'il tenait est relâché. Ses
  pédales, ses boutons et ses changements de programme continuent de
  fonctionner : on peut donc encore choisir un son pendant qu'il est coupé. La
  liste des entrées le marque *coupé*, et la configuration s'en souvient. La
  tablette a le même interrupteur : **Muet** à côté du nom de chaque clavier,
  rouge et affichant **Coupé** tant qu'il est actif.
- **Un voyant sur chaque entrée** dans la liste clignote chaque fois que du MIDI
  y arrive, depuis le clavier ou depuis un contrôleur qui lui est ajouté. Pas de
  clignotement quand vous jouez : le clavier n'atteint pas cette entrée --
  regardez son **Appareil MIDI**. Un clignotement mais pas de son : cela arrive,
  et c'est plus loin que quelque chose cloche (le **Canal**, ou un son qui ne
  contient rien).
- **Le moniteur MIDI** (**Options ▸ Entrées ▸ Moniteur MIDI...**) liste chaque
  message que vos entrées entendent, à mesure qu'il arrive : l'entrée,
  l'appareil d'où il vient, le canal sur lequel il a été envoyé, ce que c'était
  (*Note on C3*, *Contrôleur 64 = 127 Hold Pedal*, *Changement de programme 5*)
  et ce qu'il est devenu. C'est cette dernière colonne qu'il faut lire quand
  quelque chose ne répond pas : *déplacé au can. 3* pour le message d'un
  contrôleur ajouté ramené sur le canal du clavier ; *accepté* pour un changement
  de programme qui est passé ; *ignoré : Sur canal attend le can. 2* ou *ignoré :
  Répondre aux changements de programme est désactivé* pour un qui n'est pas
  passé ; *pas le canal de cette entrée* pour toute autre chose arrivée sur un
  canal qui n'est pas celui de l'entrée. **Pause** immobilise la liste pour la
  lire ; **Effacer** la vide. Il ne montre que les appareils qui appartiennent à
  une entrée : celui qui n'est sur aucune n'est pas entendu du tout.

  ![Le moniteur MIDI](images/midi-monitor.png)

  *Un clavier sur le canal 1 avec un boîtier de pads ajouté, et **Sur canal**
  réglé sur C 2 : les notes des pads sont ramenées sur le canal du clavier, et
  seul le changement de programme envoyé sur le canal 2 est accepté.*
- Un clavier qui parle MIDI 2.0 est entendu en MIDI 2.0 sans rien faire : ses
  boutons, ses pédales, la pression et le pitch bend arrivent en pleine
  résolution au lieu des 128 pas du MIDI 1.0, si bien qu'un mouvement lent d'un
  bouton assigné, d'un bouton du clavier ou du fader d'une sortie se fait en
  douceur et non par petits sauts. Les plugins reçoivent toujours du MIDI 1.0,
  que presque tous comprennent ; la vélocité leur arrive donc de toute façon en
  128 pas. **Entendre en MIDI 1.0**, sur la ligne du clavier dans **Vos
  claviers**, est pour celui qui se comporte mal quand il est entendu en MIDI
  2.0 ; cela concerne le clavier, et vaut donc pour toutes les entrées qui en
  jouent. Sous Linux, il faut un noyau et un ALSA assez récents pour parler MIDI
  2.0 (Linux 6.5 et ALSA 1.2.10 ou plus récents) ; sous macOS et Windows, cela
  dépend de la prise en charge du MIDI 2.0 par le système. Pas encore essayé
  avec un vrai clavier MIDI 2.0 : dites-nous ce que cela donne.
- **Sortie** -- la sortie où va le son de cette entrée. Voyez *Sorties et effets
  master*.

**- Retirer** enlève une entrée et tous ses sons, après avoir demandé
confirmation. Le nombre n'est pas limité à deux ; ajoutez une entrée pour un
pédalier, un second clavier ou un pad de batterie.

### Un autre clavier à sa place : ses commandes

**Contrôles...**, à côté d'*Ajouter un contrôleur...* sous une entrée, liste tous
les contrôleurs auxquels la configuration donne un rôle sur ce clavier : les
assignations des sons, les boutons des panneaux propres aux sons, les boutons
rotatifs et interrupteurs du clavier, les rôles des pédales, les déclencheurs
des parties. Chacun dit ce qu'il fait (« Cutoff dans 12 sons ; la pédale Morceau
suivant »). Donnez un nom à chacun -- *Pédale d'expression*, *Sustain* -- et il
sera plus facile à retrouver.

Quand le clavier est remplacé par un autre -- un clavier prêté dans un festival,
un neuf à la maison -- sa pédale ou son bouton peut envoyer un autre numéro. Au
lieu de changer chaque son, appuyez sur **Associer** à côté du contrôleur et
bougez cette commande sur le nouveau clavier : à partir de là, elle fait ce que
faisait l'ancienne, dans chaque son et chaque rôle. La ligne dit alors *vient du
CC 4* ; **Annuler** remet les choses comme avant, et **Entendre de nouveau chaque
contrôleur tel quel** les oublie tous, pour le retour de l'ancien clavier. Un
contrôleur sans rôle dans la configuration -- une pédale d'expression qui va
directement aux plugins -- peut être ajouté avec **Ajoutez-en un** et associé de
la même façon. Tout cela est enregistré avec la configuration.

### Entrées audio

Une entrée audio a, à la place des instruments :

- **Canaux audio** -- lesquelles des entrées de l'interface elle écoute : un seul
  canal (mono, envoyé des deux côtés) ou une paire. La liste propose les canaux
  ouverts dans **Audio...** ; si elle dit qu'aucune entrée n'est ouverte,
  choisissez-y d'abord un périphérique d'entrée et cochez ses canaux.
- **Appareil MIDI de commande**, **Canal** et les réglages de changement de
  programme fonctionnent comme pour un clavier. Les changements de programme
  parcourent les sons comme ils le font sur un clavier ; les contrôleurs
  pilotent les paramètres d'effets assignés, la pédale de tap tempo, les
  footswitches de morceau et le volume d'une sortie. Les notes sont transmises
  aussi aux effets -- un vocodeur ou un harmoniseur en a besoin -- même s'il n'y
  a pas ici d'instrument pour les jouer.
- **Suit (pour Harmonie, Vocodeur)** -- une entrée de clavier dont cette entrée
  entend aussi les touches, ou une autre entrée audio -- une guitare -- dont elle
  entend les accords, pour que l'Harmonie ou le Vocodeur d'une voix suive les
  accords joués là (voyez *Harmonie et Vocodeur : une voix qui suit les touches*,
  sous Effets). Le clavier ou la guitare joue toujours son propre son ; la
  renommer ne rompt pas le lien. (aucun) n'entend que l'appareil MIDI de pilotage
  ci-dessus.
- Chaque son a un **NIVEAU D'ENTRÉE** (dans l'en-tête du panneau des effets) et
  ses effets, ajoutés avec **+ Ajouter un effet**. Un son sans effets laisse
  passer le signal directement, à son niveau d'entrée.
- Un **indicateur de niveau** montre ce qui arrive, avant le réglage du niveau
  d'entrée : sur la ligne de l'entrée, à côté de ce réglage, sur l'affichage de
  scène et sur la tablette. Vert jusqu'à -12 dB, ambre jusqu'à -3, rouge
  au-dessus, avec un repère qui reste allumé deux secondes après que le signal a
  touché le maximum. Réglez le gain de l'interface pour que ce que vous jouez de
  plus fort reste hors du rouge ; le niveau d'entrée sert à équilibrer les sons
  entre eux, pas à rattraper une entrée trop forte.

Le bouton **GUI** de la tablette ouvre les effets d'une entrée audio comme il
ouvre les instruments d'un clavier.

### L'accordeur

*En vidéo :* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) ajoute une guitare en entrée audio, l'accorde, lui
donne des sons, des effets d'entrée et une réverbération partagée, et ouvre le
mixage.

Le panneau des effets d'une entrée audio a un bouton **Accordeur** à côté de son
indicateur de niveau. Jouez une corde ou une note : la fenêtre montre la note
(A2, E4...), une aiguille qui penche à gauche quand vous êtes trop bas et à
droite quand vous êtes trop haut, ainsi que les cents et les hertz. Elle passe au
vert à moins de 3 cents. L'accordeur entend le si grave d'une basse cinq cordes,
et monte jusqu'à environ 1,5 kHz.

Un footswitch peut l'ouvrir et le fermer : **Pédales...** contient **Accordeur
marche / arrêt**, qu'on associe comme n'importe quelle autre pédale. Enclenché
sur le contrôleur propre à une entrée audio, il accorde cette entrée ; n'importe
où ailleurs, la première entrée audio.

**Couper le son pendant l'accordage** (actif tant que vous ne le décochez pas)
évite au public de vous entendre vous accorder : tant que la fenêtre est
ouverte, le son de l'entrée ne reçoit rien -- une réverbération ou un delay
continue de s'éteindre -- et fermer la fenêtre le ramène aussitôt. L'accordeur
n'écoute que tant que sa fenêtre est ouverte.

## Sons

La colonne du milieu, ce sont les 128 sons, numérotés comme le sont les messages
de changement de programme de votre clavier (000-127), et les mêmes numéros
apparaissent partout où StageRig nomme un son. Un son en **gras avec un nombre
d'instruments** contient quelque chose : le nombre est vert quand le son est
chargé, orange pendant qu'un de ses plugins se charge, et gris quand il n'est
pas chargé. Le son d'une entrée audio dit *directement*, ou combien d'effets il
a.

- **Cliquez** sur un son pour en faire le son actuel et le modifier.
- **Nommez-le** dans le champ sous la liste. Les noms apparaissent dans la liste
  et rendent une set list lisible de loin.
- **Copier** / **Coller** dupliquent un son entier, y compris l'état des plugins,
  vers un autre numéro. C'est la façon rapide de faire une variante d'un son.
- **Déplacer...** met le son à un autre numéro, pour ranger un jeu de sons.
  Choisissez le numéro : un numéro vide le prend, et un son qui s'y trouve déjà
  échange sa place avec lui. Les morceaux et leurs parties suivent : chaque
  morceau joue donc toujours ce qu'il jouait, et le clavier reste sur le son. Un
  changement de programme venu d'un clavier ou d'une application de partitions
  choisit par numéro : envoyez le nouveau numéro pour l'y trouver. Le
  déplacement recharge les deux sons tels qu'ils sont enregistrés : un niveau
  changé seulement pour la partie en cours revient à celui du son.
- **Effacer** vide un son, après avoir demandé confirmation. **Coller** ne
  demande rien : il remplace ce qui se trouvait à ce numéro.

Chaque son qui contient quelque chose est chargé au démarrage et le reste : les
changements de programme sont donc instantanés. Cela coûte de la mémoire :
chaque plugin est une copie complète, sauf si c'est un instrument partagé (voyez
*Un plugin, plusieurs sons*).
Si l'ordinateur vient à manquer de mémoire -- moins de 1,5 Go environ de libre --
StageRig cesse d'en charger davantage et le dit ; ce qui est chargé le reste, et
le reste se charge quand vous le choisissez.

**Options ▸ Entrées ▸ Libérer de la mémoire**
(désactivé par défaut) est pour un ordinateur qui ne peut pas contenir tout
l'ensemble. Un son se charge alors quand vous le choisissez, ce qui prend le
temps qu'il faut à ses plugins (plusieurs secondes pour Kontakt), et il est
déchargé dès que vous passez à un autre.

**Options ▸ Entrées ▸ Laisser sonner les notes tenues lors d'un changement de programme** (actif par défaut)
signifie qu'un changement de programme laisse au son précédent ce que vous êtes
en train de tenir : les touches encore enfoncées et la pédale de sustain y
continuent de sonner, en suivant les molettes et les pédales, jusqu'à ce que
vous relâchiez. Les nouvelles notes vont au nouveau son dès l'instant du
changement. Désactivez-le pour une coupure nette au changement -- des sons
percussifs, ou un changement que vous voulez exactement sur le temps.

**Traîne** (dans la barre d'outils) est la durée pendant laquelle le son sortant
continue de sonner ensuite -- après que vous avez relâché si l'option est
active, après le changement si elle ne l'est pas.

### Trouver un son

**+ Ajouter un instrument... ▸ Trouver un son...** cherche dans tous les sons de
cet ordinateur à la fois : les sons prêts, les instruments échantillonnés, les
programmes intégrés de chaque plugin, et les sons que vos plugins ont dans des
fichiers -- les patches de Surge XT et d'OB-Xf, les presets d'Odin 2, toutes les
voix des cartouches DX7 de Dexed, les banques de WJ-8000, les presets VST3, les
sons NKS des éditeurs, et ceux que vous avez gardés sous les **Presets...** d'un
instrument. Tapez des mots pris dans le nom d'un son, un plugin, son éditeur, une
bibliothèque d'échantillons ou un type de son, dans n'importe quel ordre : *warm
pad*, *dx7 bass*, *surge keys*, *zynaddsubfx strings*, *black and blue*. Chaque
mot doit se trouver quelque part dans le nom du son, son plugin ou son éditeur,
son type, la bibliothèque ou le pack où il est, ou les groupes et étiquettes de
l'éditeur ; ceux dont le nom commence par vos mots viennent en premier, et les
sons prêts avant les autres. Le premier menu à côté du champ s'en tient aux sons
d'un seul plugin, ou aux seuls sons prêts ou seuls instruments échantillonnés,
chacun avec leur nombre ; le second s'en tient à un type (Basses, Pads...).

Entrée, un double clic ou **Ajouter à ce son** met celui qui est choisi dans le
son que vous modifiez : un son prêt, comme l'ouvre **Son prêt** ; toute autre
chose, comme un nouvel instrument qui le joue, qui se charge puis prend le son.
Un son vide prend aussi son nom. La fenêtre reste ouverte, pour que vous puissiez
ajouter une couche ensuite ; retirez-en une avec son X.

**Favoris.** Chaque son prêt, les vôtres dans *My sounds* compris, a une étoile
au bout de sa ligne. Cliquez dessus, ou appuyez sur **Ctrl+D** sur la ligne
choisie, pour faire de ce son un favori ; recommencez pour l'enlever.
**Favoris**, en haut à droite, ne montre que ceux-là, et ce que vous tapez ne
cherche que parmi eux. Ils viennent aussi en premier sous **+ Ajouter un
instrument... ▸ Son prêt**, dans un menu **Favoris** à eux. Les presets propres à
un plugin ont, eux, leurs étoiles dans ses **Presets...** (voyez *Les presets du
plugin*). Une étoile appartient au fichier du son : renommez ou déplacez le
fichier et elle est perdue.

La liste se remplit au fil de la recherche : d'abord ce qui se lit vite, les
fichiers des plugins un instant plus tard. Certains sons ne sont connus que du
plugin en marche : ses programmes intégrés, et les sons qu'un plugin CLAP liste
lui-même (la manière standard dont un CLAP dit à son hôte où sont ses sons :
Surge XT en liste près de 3 000). StageRig lance donc chaque plugin une fois,
isolément et en arrière-plan, pour le lui demander : de lui-même, une demi-minute
après son démarrage et chaque fois qu'un plugin est installé ou mis à jour, en
attendant tant que l'installation charge ses sons. Les plugins Windows viennent
en dernier, car chacun démarre Wine et prend plus de temps. Les réponses sont
gardées dans *Program names.json* à côté des réglages, et Trouver un son les a
donc aussitôt ; ouvert pendant que des plugins sont encore en lecture, la ligne
sous la liste dit lesquels, et leurs sons arrivent à mesure que chacun est fini.
Les sons d'un plugin CLAP sont aussi dans ses **Presets...**. Les sons des plugins
ne sont pas mis à un même volume comme le sont les sons prêts : cliquez sur
**Égaliser** à côté du niveau de l'instrument une fois qu'il est en place, et
jouez quelques secondes.

Tous les sons ne sont pas listés. Certains plugins ne donnent à StageRig aucun
moyen de voir leurs sons : les instruments de Kontakt et les presets de Serum 2,
par exemple, ne se montrent que dans la fenêtre du plugin. Ajoutez le plugin
comme instrument et choisissez-y le son ; le son que vous modifiez le garde.

### Trouver un plugin, et plugins favoris

Avec beaucoup de plugins installés, les menus par éditeur s'allongent.
**+ Ajouter un effet... ▸ Trouver un effet...** liste tous les plugins d'effets de
cet ordinateur dans une seule fenêtre : tapez, et la liste se réduit à ceux qui
ont chacun des mots tapés dans leur nom, leur éditeur, leur format ou leur type
(« reverb », « calf comp », « valhalla »), quel que soit le menu d'éditeur où ils
se trouvent. Haut et Bas parcourent la liste ; Entrée ou un double clic ajoute
celui qui est choisi aux effets d'où la fenêtre a été ouverte, et la fenêtre
reste ouverte pour le suivant. **+ Ajouter un instrument... ▸ Plugin
d'instrument ▸ Trouver un plugin...** fait de même pour les instruments.

Chaque ligne a une étoile au bout. Un clic dessus, ou Ctrl+D sur la ligne
choisie, fait de ce plugin un favori ; le même geste enlève l'étoile. Les favoris
viennent en premier dans les menus, sous **Favoris**, au-dessus des éditeurs,
pour les instruments, les effets et les effets MIDI : les quelques-uns que vous
utilisez le plus sont donc à un clic. Le bouton **Favoris** de la fenêtre ne
montre que ceux-là. Une étoile vaut pour le plugin dans un format : donnez une
étoile au VST3 de Surge XT, et son CLAP reste où il était.

**Noter les plugins pour les autres musiciens.** **Noter...** dans cette fenêtre
(ou un clic droit sur une ligne), et **Noter...** dans la fenêtre **Plugins**
pour le plugin qui y est sélectionné, donnent à un plugin une note de 1 à 5. La
colonne **Note** de la fenêtre Plugins montre la moyenne de chaque plugin,
combien de personnes l'ont noté et votre propre note ; un clic sur son en-tête
met les mieux notés en premier. Les notes sont partagées par la bibliothèque de
StageRig, avec celles données dans VST Environment, une par ordinateur et sans
votre nom ; retirez la vôtre de la même façon. La note que les musiciens donnent
à un plugin apparaît ici sur sa ligne (*noté 4.3/5*) et après son nom dans les
menus d'ajout ; un long menu d'ajout liste aussi, vers le haut, jusqu'à huit des
mieux notés, sous **Les mieux notés par les musiciens** (3,5 ou plus, en tenant
compte du nombre de notes). **Mieux notés**, à côté du champ de recherche, met
les mieux notés en premier : un plugin bien noté par beaucoup de musiciens passe
avant un plugin noté une seule fois, et celui que personne n'a noté se place au
milieu, au-dessus de ceux que beaucoup ont trouvés mauvais. Les notes vont avec
la recherche de mises à jour (Options ▸ StageRig) : la bibliothèque ne les
accepte que des ordinateurs dont elle a déjà eu des nouvelles, et StageRig
récupère les notes de tout le monde toutes les quelques heures tant que la
recherche de mises à jour est active.

### Sons prêts

Un son prêt est un son entier dans un fichier : ses instruments, leurs splits,
leurs superpositions et leurs niveaux, ses effets, ses assignations de boutons.
**+ Ajouter un instrument... ▸ Son prêt** liste ceux de cet ordinateur par type
de son (Pianos et claviers, Cordes, Orgues...), chacun avec ce qui le produit
entre parenthèses : le plugin, *Warm Pad (Surge XT)*, ou *échantillonné* pour les
instruments échantillonnés. Pianos et claviers, le plus long, est rangé par
instrument (Pianos acoustiques, Pianos électriques, Clavinets et clavecins), et un
son qui existe en plusieurs variantes les a dans un menu sous son nom. Un son doté d'un panneau de boutons fait pour lui
(les pianos modélisés, le Rhodes, les orgues à roues phoniques) porte la mention
*boutons* à droite, et **Avec des boutons à l'écran**, tout en haut, ne liste que
ceux-là. Choisissez-en un et il devient le son sur lequel vous
êtes, et lui donne son nom. À partir de là, c'est un son ordinaire : changez ce
que vous voulez.

Quand le son sur lequel vous êtes a déjà des instruments, StageRig demande quoi
faire :

- **Ajouter à côté** ajoute les instruments du son prêt à ceux qui sont déjà là,
  chacun sur sa propre ligne, avec leurs effets, leurs assignations de boutons et
  leurs actions. C'est ainsi qu'on superpose : ouvrez deux fois le même son prêt
  et réglez la transposition d'une ligne sur -12 pour des octaves, ou mettez une
  nappe sous un piano, puis équilibrez les niveaux des lignes. Le son garde son
  nom et ses effets sur l'ensemble du son ; les effets que le son prêt a sur
  l'ensemble de son propre son sont laissés de côté (ils changeraient aussi le
  vôtre), et la ligne d'état le dit.
- **Remplacer** met le son prêt à sa place : ses instruments, ses effets et ses
  assignations disparaissent. Il n'y a pas d'annulation.

[StageRig Sounds](#instruments-échantillonnés-gratuits) en apporte 88, faits avec ses
instruments et tous réglés au même volume, pour que passer de l'un à l'autre ne
fasse pas de saut de niveau -- *Concert Grand*, *String Section* (violons, altos,
violoncelles et contrebasses répartis sur le clavier), *Rhodes with Bass Split*,
*Brass Section*, *Church Organ*. Quelques-uns utilisent des instruments de deux
packs ; tant que les deux ne sont pas installés, le menu dit ce qu'il manque au
son.

**Enregistrer ce son comme son prêt...** (dans le même menu) garde le son sur
lequel vous êtes parmi les vôtres, dans `My sounds` à côté des réglages ; il est
dès lors listé sous son type. **Ouvrir un fichier de son...** en ouvre un de
n'importe où -- un son que quelqu'un d'autre vous a donné, par exemple.

Un son garde les réglages de chaque plugin tels qu'ils étaient à
l'enregistrement : il ne joue donc que là où ses plugins sont installés. En
ouvrir un à qui il manque quelque chose dit quoi : un instrument est gardé, et
joue une fois son plugin installé ; un effet est laissé de côté. Un son fait avec
un plugin que vous n'avez pas (l'instrument Kontakt de quelqu'un d'autre) ne peut
pas jouer sans lui. Les réverbérations des sons prêts de StageRig Sounds sont
celles de Dragonfly, et celles de Calf là où un Linux n'a pas Dragonfly
(Fedora) : le paquet `stagerig-sounds` les apporte.

Quand il manque quelque chose et que c'est un des plugins gratuits que les
distributions proposent en paquet, le message a un bouton **Les installer** : le
système demande votre mot de passe, StageRig installe le paquet, cherche lui-même
le nouveau plugin, et rouvre le son, complet. Pour un plugin qui n'existe pas en
paquet pour votre Linux (Surge XT sur Debian, OB-Xf partout sauf sur Arch), il
vous indique la page de son éditeur ; un plugin payant (l'instrument Kontakt de
quelqu'un) manque, tout simplement.

#### La bibliothèque communautaire

**+ Ajouter un instrument... ▸ Son prêt ▸ Bibliothèque communautaire...** ouvre
les sons que d'autres musiciens ont partagés -- sur
<https://stagerig.org/library> dans un navigateur, ou dans cette fenêtre. Chacun
dit avec quoi il joue et marque ce que cet ordinateur n'a pas, avant que vous le
récupériez. L'approchant suffit : un instrument échantillonné que le son nomme et
que cet ordinateur a sous un autre nom -- un piano Salamander, quand
l'Accurate-Salamander Grand Piano du paquet de sons est là -- joue à sa place et
la ligne d'état le dit, et un plugin que le son nomme par un chemin de
l'ordinateur où il a été fait est retrouvé par son nom. Un plugin que le son a
dans une version et cet ordinateur dans une autre -- un son fait avec le VST3 de
Dexed, joué ici par son LV2 -- joue le même son, transféré quand le plugin le
garde de la même façon dans chaque version, ce que font ceux faits avec JUCE
(Surge XT, Dexed, Vital et bien d'autres) ; celui qui ne le fait pas garde son
propre son par défaut, et la ligne d'état le dit.

Des jeux d'effets se partagent dans la même bibliothèque : voyez
[Effets prêts](#effets-prêts--un-jeu-deffets-gardé-tel-que-réglé).
Là où rien d'assez proche n'est présent, le son s'ouvre quand même et pose la
question : pour chaque instrument nommé que cet ordinateur n'a pas, choisissez un
des vôtres pour le jouer -- vos instruments échantillonnés du même type d'abord,
puis tous les plugins d'instruments -- ou laissez-le de côté ; les niveaux, les
zones et les effets du son restent comme ils étaient. Laissez **Se souvenir de
ces choix** coché et la correspondance est gardée (`Stand-ins.json` à côté des
réglages) : le prochain son qui nomme le même instrument s'ouvre avec votre
choix, sans demander, et la bibliothèque le montre comme jouable. Un plugin est
reconnu par ce qui l'identifie où qu'il soit installé -- l'identifiant de classe
d'un VST3, l'identifiant d'un CLAP, l'adresse d'un LV2 -- si bien qu'un son le
retrouve sous n'importe quel nom de fichier, qu'il passe par un pont depuis
Windows ou non. **Utiliser dans <son>** le met dans le son sur lequel vous étiez
(et le garde sous Son prêt, dans `My sounds/
Community`) ; **Garder pour plus tard** ne fait que le garder. **Installer ce
qu'il faut** fait la même chose que plus haut pour ses plugins gratuits
manquants ; un son fait avec un plugin Windows le dit, et le bouton mène alors à
VST Environment (voyez *Plugins Windows*).

**Des notes sur un son.** Choisissez un son dans la bibliothèque et ce que les
musiciens en ont écrit s'affiche à droite : comment il se joue, à quoi il
convient, ce qu'il faut y monter. Tout le monde peut les lire. Une fois
connecté, tapez une ligne dans le champ en dessous et appuyez sur **Publier** ;
une note fait 500 lettres au plus, et s'affiche avec votre prénom. La personne
qui a partagé le son peut **Répondre** une fois à chaque note -- ce n'est pas une
conversation, juste un mot en retour. **Retirer** reprend une de vos notes, et
**Signaler** en indique une qui ne devrait pas être là à ceux qui tiennent la
bibliothèque. Pour parler d'autre chose -- demandes, aide, vos propres
configurations -- la page web de la bibliothèque renvoie aux discussions de
StageRig.

**Les bibliothèques d'échantillons dont un son a besoin.** Un son fait avec un
instrument échantillonné emporte ses réglages, jamais ses enregistrements : il
vous faut la même bibliothèque d'échantillons sur votre ordinateur. La
bibliothèque communautaire dit laquelle -- *Felt Piano (de la banque « Quiet
Felt » : non installé)* -- et, quand la personne qui partage a donné sa page web,
**L'obtenir chez son éditeur...** l'ouvre. Téléchargez-y la bibliothèque, puis
**Options ▸ Sons et plugins ▸ Ajouter un fichier .zip...** (ou **Ajouter un
dossier...**), et le son trouve son instrument : par son nom et, là où deux de
vos bibliothèques ont un instrument du même nom, celui de la bibliothèque avec
laquelle le son a été fait. Rien n'a besoin d'aller à un endroit particulier. Un
instrument de StageRig Sounds est retrouvé de la même façon et vient avec
**Télécharger des sons et des plugins...**. Là où la bibliothèque n'est pas
présente mais où vous avez un instrument semblable, la ligne dit lequel jouera à
la place.

L'ordinateur de scène est souvent hors ligne. Parcourez la bibliothèque à la
maison sur un téléphone ou un ordinateur portable, téléchargez le fichier du son,
transportez-le, et ouvrez-le avec **Ouvrir un fichier de son...** ; ou
récupérez-le sur l'ordinateur de scène pendant qu'il est en ligne, et il reste
sous Son prêt quand il ne l'est plus.

Pour partager un son à vous : **Se connecter pour partager...** -- avec votre
compte Google, dans votre navigateur, ou avec un code à six chiffres que la
bibliothèque vous envoie par e-mail, qui ne demande aucun compte (pour parcourir,
aucune connexion n'est nécessaire) -- puis **Partager ce son...** ou **Partager
un fichier de son...**. Donnez-lui un nom, un type et une phrase, et cochez la
case : tout ce qui est dans la bibliothèque est donné à tout le monde, dans le
domaine public (CC0), si bien que n'importe qui peut l'utiliser, le changer et le
transmettre. Votre prénom (et une initiale, si vous vous êtes connecté par code
reçu par e-mail) l'accompagne, rien d'autre. Les réglages de ses plugins partent
avec lui ; les plugins eux-mêmes, non : partagez donc, quand vous le pouvez, des
sons faits avec des plugins gratuits. Les contrôleurs que vous lui avez associés
restent chez vous, tous sauf la molette et les pédales, puisque le clavier d'une
autre personne en a d'autres. Il en va de même d'un instrument échantillonné :
ses enregistrements restent sur votre ordinateur, et seul le son est partagé.
Quand il vient d'une bibliothèque à vous, et non de StageRig Sounds, le
formulaire nomme la bibliothèque et demande **Où obtenir** celle-ci : donnez sa
page web, et les musiciens qui ne l'ont pas y sont envoyés. (C'est aussi pourquoi
un son fait avec une bibliothèque que vous n'avez pas le droit de transmettre,
venue de Pianobook par exemple, peut être partagé : rien de la bibliothèque ne
quitte votre ordinateur.) **Signaler...** indique à ceux qui tiennent la
bibliothèque un son qui ne devrait pas y être ; il faut être connecté, comme pour
partager. Le champ de recherche de la fenêtre cherche dans les noms, les types,
les plugins et les personnes qui ont partagé, la case à côté se limite à un type,
et **Actualiser** interroge de nouveau la bibliothèque. Une fois connecté, le
bouton de connexion affiche **Se déconnecter**. Les étoiles se donnent sur la
page web de la bibliothèque.

Un son que vous avez partagé dit *partagé par vous*. Choisissez-le, une fois
connecté, et deux boutons prennent la place de Signaler : **Remplacer par ce
son...** met le son sur lequel vous êtes à sa place, pour tout le monde, en
gardant ses étoiles et ses téléchargements (le formulaire propose son nom, son
type et sa phrase, à garder ou à changer), et **Retirer...** l'enlève de la
bibliothèque. Les musiciens qui l'ont déjà récupéré gardent leur copie dans les
deux cas. On peut faire la même chose sur <https://stagerig.org/library> :
**Modifier** sur votre son change ses mots, ou remplace son fichier par un que
vous avez enregistré.

### Grouper les sons

Chaque son peut porter un groupe : **Orgues**, **Cordes**, **Cuivres**, ce qui
convient à votre concert. Tapez-le dans le champ sous le nom du son, ou appuyez
sur le petit bouton à côté pour choisir un groupe déjà utilisé sur cette entrée.

Un groupe est une étiquette, pas un dossier : le numéro d'un son est fixe, parce
que c'est ce que votre clavier envoie ; grouper ne déplace et ne renumérote donc
jamais rien. Cela permet de s'y retrouver parmi 128 sons : l'onglet Sons de la
tablette montre une rangée de boutons de groupe pour filtrer, et la liste
imprimée donne à chaque groupe sa propre section. Les groupes appartiennent à une
entrée : les deux claviers peuvent donc avoir chacun leur groupe « Claviers ».
Les sons sans groupe ne sont jamais cachés : la tablette les liste sous **Sans
groupe**, la liste imprimée sous *Autres*.

## Les instruments d'un son

Chaque instrument est une voie du son (un « slot », dans le vocabulaire des hôtes
de plugins), et les notes la traversent dans cet ordre :

```
les notes de l'instrument -> [ chaîne MIDI ] -> le son -> [ effets ] -> niveau, pan
```

- **Le son** est un plugin d'instrument ; un appareil MIDI -- un synthé ou un
  expandeur matériel, un contrôleur de lumières -- joué par un port MIDI (voyez
  *Appareils MIDI*) ; le **Lecteur General MIDI** intégré ; **Le son d'un autre
  clavier**, qui confie les notes à un des sons de cette entrée, par son nom, ou
  à ce qu'elle est en train de jouer ; ou un **Instrument partagé**, un seul
  plugin chargé une fois et joué depuis plusieurs sons, chacun sur son canal
  (voyez *Un plugin, plusieurs sons* plus bas).
- **La chaîne MIDI** travaille sur les notes avant que le son ne les entende :
  des effets MIDI (un arpégiateur, un générateur d'accords), et des appareils
  MIDI qui doivent jouer avec. Voyez *La chaîne MIDI d'un instrument* plus bas.
- **Les effets** travaillent sur le son -- voyez *Effets*.

Les commandes propres à l'instrument passent en premier : ses zones de clavier et
de vélocité, sa transposition, sa courbe et ses canaux décident des notes qui
entrent. De gauche à droite :

| Commande | Ce qu'elle fait |
|---|---|
| **Case à cocher** | Active l'instrument. Désactivé, il est muet mais reste chargé. |
| **Icône** | L'icône du plugin quand il en a une, sinon une pastille de couleur avec ses initiales. |
| **Nom** | Le nom et le format du plugin, et le son qui lui a été donné avec **Presets...** (`Super 8: Moon Harp`). En rouge, il n'a pas pu se charger ; survolez-le pour savoir pourquoi. |
| **Presets...** | Les sons du plugin, de partout où StageRig peut les trouver, à essayer en jouant pour en garder un dans ce son (voyez *Les presets du plugin* plus bas). Plugins seulement. |
| **Boutons physiques** | Ce que les huit boutons du clavier tournent sur ce plugin, montré sous la forme des huit boutons, et comment ses touches s'allument. Identique sur n'importe quel clavier et dans chaque son qui a ce plugin (voyez *Claviers : boutons rotatifs, touches de commande, écrans et lumières*). Plugins seulement. |
| **Fenêtre** | Ouvre la fenêtre du plugin. Affiche **Recharger** à la place si le plugin a planté et a été laissé éteint (voyez *Quand quelque chose lâche sur scène*) ; un appareil MIDI a ici **Appareil...**, le lecteur General MIDI **Presets...**. |
| **X** | Retire l'instrument, après avoir demandé confirmation. |
| **NIVEAU** | Le niveau de cet instrument, appliqué après ses effets, de -60 à +12 dB. Double-cliquez pour 0 dB. Un appareil MIDI ne le montre (avec **PAN**, **VERS LA SORTIE** et ses effets) qu'une fois que son audio revient sur des entrées de l'interface (voyez *Appareils MIDI*). |
| **Égaliser** | À côté du niveau : amène cet instrument au même volume que vos autres sons. Cliquez dessus et jouez comme vous le feriez dans un morceau ; après environ cinq secondes de son, il est monté ou baissé, de 30 dB au plus, et le niveau reste à 0 pour que vous le régliez à votre goût. Allumé une fois l'égalisation faite : cliquez de nouveau pour la refaire ou pour le remettre comme il était. Un instrument échantillonné est égalisé tout seul, d'après ses fichiers, un instant après que vous l'avez ajouté. Les sons enregistrés avant l'arrivée de cette fonction restent comme ils sont. |
| **PAN** | La position stéréo, *centre*, `L 40`, `R 25`. Double-cliquez pour le centre. |
| **TRANSPOSER** | Décale les notes entrantes de cet instrument en demi-tons, jusqu'à trois octaves dans les deux sens ; `+12 st` est une octave plus haut. (Le **Transposer** d'un morceau est autre chose : il décale tous les claviers pour ce titre. Voyez *Créer un morceau*.) |
| **DU CANAL** | De quels canaux MIDI cet instrument prend ses notes : *Tous les canaux*, normalement, ou n'importe quel ensemble d'entre eux : le premier canal que vous choisissez veut dire celui-là seul, chaque choix suivant en ajoute ou en retire un, et décocher le dernier revient à tous. Avec l'entrée sur *Tous les canaux*, un son peut donner à chaque canal ses propres instruments -- voyez *Répartir par canal* plus bas. |
| **VERS LE CANAL** | Sur quel canal est l'instrument lui-même : *Même canal* que celui où les notes sont arrivées, normalement. Réglez-en un pour un synthé matériel, ou un plugin multitimbral comme Kontakt avec un son par canal. Un instrument partagé est toujours sur un canal à lui. |
| **VERS LA SORTIE** | Affiché quand la configuration a plus d'une sortie. Sur quelle sortie joue l'instrument : *Celle du clavier*, normalement, ou une à lui -- le piano sur 1-2 et l'orgue sur 3-4 depuis un seul clavier, pour que la console les équilibre. Sur sa propre sortie, il y va directement après ses propres effets, son niveau et son pan : les effets du son et les effets d'entrée du clavier ne s'y appliquent pas, mais il atteint toujours les effets partagés. |
| **ZONE DE CLAVIER** | Deux poignées : la touche la plus grave et la plus aiguë qui atteignent cet instrument. La légende écrit la zone en toutes lettres. |
| **VÉLOCITÉ** | Deux poignées : le note-on le plus doux et le plus fort qui atteignent cet instrument. |
| **COURBE DE VÉLOCITÉ** | Transforme la force que votre jeu semble avoir pour le plugin, de *100 % plus doux* à *+100 % plus fort* en passant par *linéaire*. **Dessiner...**, à côté, dessine la courbe par points (voyez plus bas) ; la barre courbe alors ce dessin, pour un rapide plus doux ou plus dur, et son milieu affiche *courbe dessinée* au lieu de *linéaire*. |

### Les presets du plugin

**Presets...** sur un instrument liste tous les presets que StageRig peut trouver
pour ce plugin, en un seul endroit, quel qu'en soit l'auteur :

- **Gardés par vous** -- les presets que vous avez ajoutés avec **Garder le
  preset joué...** (plus bas).
- **Les presets du plugin** -- la liste qu'un plugin donne à son hôte, quand il
  en a une vraie (les presets des plugins LV2, beaucoup de synthés).
- **Presets VST3** -- les fichiers de presets standard qu'installe l'éditeur d'un
  plugin (`VST3 Presets/<maker>/<plugin>`, sous Linux et dans les préfixes Wine).
- **Les fichiers de patches de l'éditeur** -- pour Surge XT, ses patches d'usine
  et ceux de tiers, ainsi que ceux que vous avez enregistrés dans sa propre
  fenêtre (`Surge XT/Patches` sous Documents), groupés comme le fait l'éditeur ;
  sa version CLAP les liste aussi.
- **Cartouches DX7** -- pour Dexed (plus bas).
- **Banques DW-8000** -- pour WJ-8000 (plus bas).
- **Les presets NKS de l'éditeur** -- pour les plugins de Native Instruments et
  les nombreux autres étiquetés *NKS ready* (Super 8, Spitfire, les SWAM d'Audio
  Modeling et d'autres), avec leurs banques et leurs types. StageRig les trouve
  tout seul, une minute environ après son démarrage.

Un plugin à qui son éditeur n'a pas donné de presets NKS peut quand même avoir
une bibliothèque faite par quelqu'un d'autre : des musiciens en partagent,
gratuitement, dans la *NKS User Library* du site communautaire de Native
Instruments, et d'autres se vendent. Téléchargez-en une, décompressez-la dans le
dossier `Sounds` à côté des réglages (dans un dossier au nom de votre choix), et
redémarrez StageRig : ses presets sont listés comme ceux de l'éditeur. Il vous
faut le plugin lui-même. Ces bibliothèques sont faites pour la version VST3 d'un
plugin ; celles de Surge XT se chargent aussi dans ses versions CLAP et LV2, et
de même celles de tout plugin qui garde ses presets de la même façon dans
chacune. Quand une autre version d'un plugin n'en liste aucun, utilisez sa
version VST3.

Un plugin qui n'a que quelques presets les montre tous. Celui qui en a beaucoup
les montre un groupe à la fois, comme les groupe son éditeur : une bibliothèque
(un Kontakt en joue plusieurs), puis ses banques, et une banque trop longue à
parcourir est présentée par type (*Piano / Keys*, *Bass*). Cliquez sur un groupe
pour y entrer ; la ligne du haut (*<  Tous les presets*) en ressort. Chaque groupe dit
combien de presets il contient, et la liste s'ouvre dans le groupe du preset joué
en ce moment.

Tapez pour chercher dans tous les groupes à la fois (`pad warm`, `bass analog`) ;
chaque preset trouvé dit dans quel groupe il est. Cliquez sur un preset, ou
parcourez la liste avec les flèches, et le plugin le joue aussitôt : vous pouvez
donc essayer des presets en jouant. Le son garde le dernier choisi, et la ligne
de l'instrument montre son nom (`Super 8: Moon Harp`). **Le preset d'avant**, en
haut, remet ce que le plugin avait quand la liste a été ouverte.

**Favoris.** Cliquez sur l'étoile au bout de la ligne d'un preset (ou faites un
clic droit dessus, ou appuyez sur **Ctrl+D** sur la ligne choisie) pour en faire
un favori : son étoile est allumée partout où vous le retrouvez, dans n'importe
quelle cartouche, banque ou dossier. **Favoris**, à côté du champ de recherche,
ne montre que vos favoris pour ce plugin, de tous les groupes à la fois, chacun
disant où il est ; ce que vous tapez ne cherche que parmi eux. Cliquez de nouveau
sur l'étoile pour en enlever un. Les favoris sont gardés en une liste par plugin,
dans les réglages. La liste des sons de la tablette a les mêmes étoiles et un
bouton **★ Favoris** : une étoile touchée d'un côté se voit de l'autre.

**Garder le preset joué...** est pour un plugin dont StageRig ne peut pas lister
les presets -- les instruments de Kontakt, entre autres. Choisissez-le comme
d'habitude dans la **Fenêtre** du plugin, puis gardez-le sous un nom : il est
dès lors dans la liste de ce plugin, pour n'importe quel son. Faites un clic
droit sur un preset gardé pour le retirer. Les presets gardés se trouvent dans le
dossier `Sounds` à côté des réglages, un dossier par plugin ; copiez-le pour les
emporter sur un autre ordinateur.

**Cartouches DX7.** Pour Dexed, **Presets...** liste par leur nom toutes les voix
de toutes les cartouches (`.syx`, 32 voix chacune), dans la liste de StageRig,
sans ouvrir la fenêtre de Dexed. Vos propres cartouches vont dans le dossier des
cartouches de Dexed (`~/.local/share/DigitalSuburban/Dexed/Cartridges`, ou sous
`$XDG_DATA_HOME` quand cette variable est définie ; pour le Dexed Windows,
`AppData/Roaming/DigitalSuburban/Dexed/Cartridges` dans son préfixe Wine), dans
des sous-dossiers si vous voulez, et sont listées la prochaine fois que vous
ouvrez **Presets...**. Choisir une voix donne à Dexed cette cartouche et cette
voix, et le son les garde, cartouche comprise : il joue donc de la même façon sur
un ordinateur qui n'a pas le fichier.

Quelques sons de DX7 sont aussi des sons prêts, sous **+ Ajouter un instrument ▸
Son prêt** : un piano électrique, une basse, des cuivres, des cloches et d'autres.

**Banques DW-8000.** WJ-8000, une copie gratuite du Korg DW-8000, numérote ses 64
programmes (de 11 à 88) et ne leur donne pas de nom : sa propre liste est donc
vide dans **Presets...**. Mettez des fichiers de banques DW-8000 (`.syx`, 64
patches chacun) dans `~/.local/share/stagerig/DW-8000 banks` (sous
`$XDG_DATA_HOME` quand cette variable est définie), dans des sous-dossiers si
vous voulez, et **Presets...** liste chaque patch sous **Banques DW-8000**, par sa
banque et son numéro -- de *Bank A 11* à *Bank A 88* -- la prochaine fois que vous
l'ouvrez ; un emplacement vide s'appelle *INIT*, et **Masquer les presets INIT**
les laisse de côté. Choisir un patch donne à WJ-8000 toute cette banque, à la
place des 64 qu'il avait, avec ce patch en jeu, et le son la garde : il joue donc
de la même façon sur un ordinateur qui n'a pas le fichier.

Un preset choisi ici est l'état complet du plugin, comme s'il avait été pris dans
sa propre fenêtre : changez-y quelque chose ensuite et le son garde le
changement. Les presets VST3 se chargent dans la version VST3 du plugin ; les
presets NKS dans celle-là, et dans une version CLAP ou LV2 qui les lit de la même
façon (c'est le cas de Surge XT).

**Les boutons suivent le preset.** Un plugin qui contient beaucoup d'instruments
-- Kontakt avant tout -- n'a pas un jeu de boutons unique : chaque instrument
qu'il contient y met ses propres commandes. Quand un preset vient de la liste de
l'éditeur, les boutons du clavier, la vue Scène et la tablette prennent les pages
de ce preset (les noms de son éditeur, dans l'ordre de son éditeur) : deux sons
avec deux instruments Kontakt ont donc chacun les bons boutons. Un instrument
choisi dans la fenêtre du plugin et gardé avec **Garder...** n'a pas de telles
pages : StageRig choisit parmi les paramètres que montre le plugin, et c'est avec
**Boutons physiques**, sur l'instrument, que vous les disposez et donnez un nom à la
disposition (une par instrument contenu dans le plugin, choisie son par son).


**+ Ajouter un instrument...** demande de quelle sorte :

- **Plugin d'instrument** -- vos plugins d'instruments, groupés par fabricant.
- **Appareil MIDI (synthé matériel, expandeur, lumières)** -- les ports MIDI des
  interfaces branchées. Quand aucune n'est connectée, il le dit ; branchez-en une
  et utilisez **Options ▸ Entrées ▸ Rechercher les appareils MIDI**.
- **Lecteur General MIDI (intégré)** -- les 128 sons standard et les kits de
  batterie, plus tout ce que sa soundfont a d'autre : GeneralUser GS ajoute 133
  variations (un clavecin accouplé, une guitare 12 cordes, une mandoline, un
  orchestre complet, des orgues qui ignorent la force de votre jeu...) et 13
  kits. **Presets...** sur l'instrument choisit celui qu'il joue -- un piano, des
  cordes, une variation listée sous l'instrument dont elle est la variante, un
  kit sur le canal 10 -- ou le laisse *selon les notes*, ce qui laisse choisir
  les changements de son contenus dans les notes : c'est ce que font les parties
  d'un fichier MIDI (voyez *Pistes d'accompagnement*). Un son rapide, sans rien à
  installer. **Presets... ▸ Soundfont** choisit le fichier d'où viennent ces
  sons, pour ce lecteur seulement : celle d'habitude (**Options ▸ Sons et plugins
  ▸ Choisir une soundfont...**), n'importe quelle autre soundfont de
  l'ordinateur, ou un fichier que vous désignez. Un son peut donc avoir le piano
  de GeneralUser et un autre un kit de batterie d'une autre soundfont. Chaque
  soundfont différente en service prend sa propre mémoire. Ouvrez la
  configuration sur un ordinateur qui n'a pas le fichier : le lecteur utilise
  celle d'habitude, et le dit.
- **Instrument échantillonné (intégré)** -- un instrument enregistré, comme un
  piano à queue échantillonné note par note, joué par StageRig lui-même sans
  plugin à installer. Le menu liste les instruments échantillonnés de cet
  ordinateur par type de son -- Pianos et claviers, Orgues, Cordes, Bois,
  Batterie et percussions, et ainsi de suite ; choisissez-en un, il est ajouté et
  il joue. **Ajouter une banque de sons** en ajoute que vous avez téléchargés,
  sous forme de fichier .zip ou de dossier, et **Choisir un fichier
  d'instrument** prend un seul fichier SFZ ou Decent Sampler, où qu'il soit. À
  partir de là, c'est un plugin comme un autre : ses commandes sont sous
  **Boutons physiques**, une pédale peut être assignée à l'une d'elles, la tablette les
  montre sous forme de curseurs, et **Presets...** en garde un réglage sous un
  nom. Il lit en mémoire le début de chaque enregistrement et le reste sur le
  disque pendant que vous jouez : un piano de deux gigaoctets n'en coûte donc
  qu'une petite partie, et il est prêt en moins d'une seconde. Une configuration
  se souvient de l'instrument par son nom : sur un autre ordinateur, il est
  retrouvé où qu'il y soit installé, et s'il n'y est pas, sa ligne montre
  **Recharger** en rouge et dit où le mettre.

  Les instruments échantillonnés existent en SFZ (un petit fichier `.sfz` et un
  dossier d'enregistrements) ou sous forme d'instruments Decent Sampler (un
  fichier `.dspreset` et ses enregistrements). Voyez *Instruments échantillonnés
  gratuits* pour savoir où en trouver, comment les ajouter et comment ils sont
  classés. Gardez-les sur un disque rapide (un SSD).
- **Le son d'un autre clavier** -- les notes vont à un des sons de cette entrée,
  par son nom (*Upper: Big Strings*), gardé chargé et jouant à côté de ce sur
  quoi se trouve Upper lui-même ; ou à **ce que joue ce clavier**. Une couche
  d'un clavier sur l'autre, ou une partie d'un fichier MIDI. Les notes arrivent
  sur le canal propre à ce clavier, comme le feraient ses touches, quand le canal
  de sortie de la ligne est *Même canal* ; choisissez-y un canal et elles
  arrivent sur celui-là.

**+ Ajouter...** sous un instrument lui ajoute :

- **Effet sur le son** -- réverbération, EQ, ampli : après l'instrument.
- **Effet MIDI sur les notes** -- un arpégiateur, un générateur d'accords : avant
  lui. Plusieurs sont intégrés, sous **Intégré** en haut de cette liste, sans rien à
  installer ni à ouvrir : **Arpégiateur** joue une à une les notes que vous
  tenez, en rythme avec le tempo de l'ensemble (vitesse, motif, octaves, longueur
  des notes et maintien sous **Réglages...**) ; **Accord** fait de chaque note un
  accord du type que vous choisissez ; **Gamme** ramène toute note étrangère à la
  gamme vers le bas, sur la note de la gamme la plus proche, si bien qu'une
  fausse note n'en est jamais une (les gammes : majeure, mineure naturelle,
  harmonique et mélodique, les modes de dorien à locrien, lydien dominant et
  phrygien dominant, double harmonique majeure et mineure -- les gammes byzantine
  et tzigane -- pentatonique majeure et mineure, blues, par tons, et les deux
  diminuées) ; **Trait** fait de chaque touche un trait de gamme, comme le joue
  une section de cordes : appuyez sur la tierce et les notes montent la gamme à
  partir d'elle, en rythme, et la dernière reste là tant que la touche est tenue.
  Une tape joue aussi le trait entier : relâchez tôt et il arrive quand même au
  bout, la dernière note se levant un pas plus tard. Ses réglages sont la
  tonalité et la gamme ; **Longueur** (une quinte, une octave, deux octaves, ou
  de 3 à 16 notes) ; **Dure**, le temps que prend le trait entier au tempo du
  morceau, d'un quart de temps à une mesure, la dernière note tombant exactement
  à la fin, si bien qu'*une octave en un temps* se fait en deux choix ;
  **Commence sur**, la touche jouée ou, au-dessus d'elle dans la gamme, de la 2e
  à la 7e, pour qu'un do puisse lancer un trait depuis mi ; et s'il va vers le
  **haut** ou vers le **bas**, ou **en montant vers la touche** ou **en
  descendant vers la touche** (il commence en dessous ou au-dessus et arrive sur
  la note que vous avez jouée ; **Commence sur** n'a alors rien à dire). **Tenir
  la dernière note tant que la touche est tenue** peut être désactivé. Un accord
  joué donne un trait à chaque voix, harmonisé dans la gamme. **Big band** fait
  de chaque touche la mélodie au-dessus de l'accord de ce degré de la tonalité,
  disposé comme le ferait une section de saxes : en do, le do joue C6, le ré Dm7,
  le mi Em7, le fa F6, le sol G7, le la Am7, le si Bm7b5, et une touche entre les
  degrés une septième diminuée, si bien qu'une note de passage chromatique est
  harmonisée aussi. **Réglages... ▸ Accords...** sur sa ligne règle les notes de
  chacun des douze. Écrivez un accord en notes avec leurs octaves, la touche
  jouée étant l'octave 4, et chaque note tombe exactement où vous la mettez : *G3
  C4 E4 A4* met le sol sous la touche, *E3 G3 A3 C4* met la touche en haut avec la
  section en dessous, et une disposition peut s'étaler sur deux octaves ou plus
  (jusqu'à huit notes). Des notes sans octave montent depuis la touche (*C E G
  A*), et un nom aussi (*C6*, *Dm7*, *G7*, *Bm7b5*, *C#dim7*, *Cmaj7*, *C6/9* ;
  *C6/E* met le mi en dessous). Laissez un degré vide et cette touche joue seule.
  Les accords d'une tonalité mineure sont ceux de son relatif majeur : la mineur
  joue donc Am7 sur la et C6 sur do. Gamme, Trait et Big band **suivent la
  tonalité du morceau** quand le morceau en a une (réglée avec **Modifier...** sur
  le morceau) : une seule chaîne sert donc pour tous les morceaux ; choisir une
  tonalité sur la ligne donne à l'effet la sienne à la place. **Humaniser** rend
  l'irrégularité d'un musicien à des notes qui arrivent trop régulières -- d'un
  arpégiateur, d'un accord, d'un trait, ou d'un clavier au toucher dur : chaque
  note arrive un peu en retard, d'une valeur différente à chaque fois (**Mise en
  place** : juste à temps, ou serré, détendu, traînant ou relâché, jusqu'à 5, 12,
  25 ou 50 ms), et un peu plus fort ou plus doucement (**Vélocité** : comme joué,
  ou jusqu'à 5, 10, 20 ou 40 dans un sens ou dans l'autre) ; la fin d'une note se
  déplace avec son début, les longueurs sont donc conservées. Mettez-le après
  l'effet dont il doit assouplir les notes. **Phrase** joue un court fichier MIDI
  depuis chaque touche -- un plan, un fill, un riff, un motif de batterie :
  **Charger un fichier MIDI...** sous **Réglages...** lit les notes (de toutes les
  pistes, à partir de la première note), et la configuration les garde : le
  fichier peut disparaître. La phrase **commence sur la touche jouée** -- sa
  première note vient se placer sur la touche, et les autres suivent -- ou joue
  **comme écrit**, la touche Do4 (ou Do3, ou Do5) la laissant telle quelle et les
  autres la déplaçant, ou **fixe**, chaque touche la jouant comme écrit
  (batterie). Elle va au tempo de l'ensemble et à la vélocité de la touche (une
  touche à 100 joue le fichier tel qu'enregistré). Une tape la joue tout entière ;
  **Arrêter quand la touche est relâchée** la coupe à la place, et **Répéter tant
  que la touche est tenue** la fait tourner jusqu'à ce que la touche se lève.
  **Phrases intégrées**, sous **Réglages...**, en a quelques dizaines pour
  commencer : **Licks** (trilles, gruppettos, un glissando, un plan de blues, un
  coup de cuivres, des walkings de basse), **Comping** (coups et rythmes sur un
  accord, pour qu'une seule touche joue un shuffle sur la septième) et **Drums**
  (rock, shuffle, swing, bossa, funk, un fill), la batterie à hauteur fixe et se
  répétant tant que la touche est tenue. Les Licks et Comping sont écrits en do :
  Do4 les joue donc tels quels et toute autre touche les déplace. Ce sont des
  fichiers MIDI dans `share/stagerig/phrases` ; ajoutez les vôtres au dossier et
  ils sont dans le menu. **Voix** fait jouer à l'instrument une seule note de ce
  que vous tenez : la note du haut, la 2e à partir du haut, la 3e, et ainsi de
  suite jusqu'à la 8e, ou la plus grave. Voyez *Une section à partir d'un accord*
  plus bas. **Trille de lèvres** le fait glisser vers une touche tapée et
  revenir, comme le font les lèvres à la trompette ; voyez *Trilles de lèvres*
  plus bas. **Contrôleur** transforme un contrôleur en un autre en route vers
  l'instrument : **Écoute** la molette de modulation, par exemple, et
  **L'instrument reçoit** le contrôleur dont l'instrument tire son vibrato, si
  bien que la molette fait vibrer la note. **Au repos, il envoie** et **Tout en
  haut, il envoie** règlent les valeurs qu'il donne aux deux bouts (la première
  plus grande que la seconde l'inverse). Le contrôleur qu'il écoute n'atteint
  plus l'instrument en tant que tel ; tout le reste passe. Les sons Modelled
  brass s'en servent : leur molette de modulation, c'est le vibrato. Chacun montre
  ses réglages en mots sur sa ligne.
  **Chutes et shakes** donne à un cuivre les chutes et les shakes d'un musicien,
  au pitch bend ; voyez *Chutes et shakes* plus bas.
- **Envoyer aussi à un appareil MIDI** -- les notes de l'instrument sortent aussi
  par un port MIDI, pour qu'un synthé matériel double le plugin, ou qu'un
  contrôleur de lumières suive les touches.

### Une section à partir d'un accord

Quatre cuivres dans un même son jouent tous chaque note que vous jouez. Donnez à
chacun une **Voix** (**+ Ajouter... ▸ Effet MIDI sur les notes ▸ Intégré ▸ Voix**)
et l'accord est réparti entre eux, une note chacun :

| Instrument | Voix joue | Dans l'accord do mi sol si |
|---|---|---|
| Trompette | la note du haut | si |
| Sax alto | la 2e note à partir du haut | sol |
| Sax ténor | la 3e à partir du haut | mi |
| Sax baryton | la 4e à partir du haut | do |

Ajoutez Voix aux instruments dans l'ordre et ils se numérotent tout seuls : le
premier prend la note du haut, le suivant celle d'en dessous.
**Réglages... ▸ Joue** permet de changer cela ; **La note tenue la plus grave**
sert à une partie de basse qui doit rester tout en bas, quel que soit le nombre
de notes.

**Avec moins de notes tenues que cela** dit ce que fait un cuivre quand il n'y a
pas de note pour lui -- trois touches enfoncées, et c'est le quatrième cuivre :

- **Joue la note tenue la plus grave** (le choix de départ). Une seule touche, et
  tous les cuivres la jouent : une ligne à l'unisson.
- **Joue la note du haut une octave plus bas**, comme un baryton double la
  mélodie.
- **Reste silencieux** : la section s'éclaircit à mesure que vous jouez moins de
  touches.

Les doigts ne tombent jamais tout à fait ensemble : Voix attend donc un instant
avant de répartir un accord, 10 ms à partir de la première touche (**Serré**) ou
25 ms (**Large**, pour un accord un peu égrené), et quelques millisecondes de
plus tant que des doigts arrivent encore. Les notes sonnent plus tard d'autant.
**Sans attente** est destiné aux notes qui arrivent exactement ensemble : après
**Big band** ou **Accord** sur le même instrument, ou sur la partie MIDI d'une
piste d'accompagnement.

À quoi vous attendre en jouant :

- Déplacez un doigt d'un degré pendant que le reste de l'accord est tenu, la
  nouvelle touche enfoncée avant que l'ancienne soit relevée : un seul cuivre
  bouge, les autres continuent. Voix considère que la nouvelle touche remplace
  l'ancienne touche la plus proche, et corrige si c'est une autre touche qui se
  relève.
- Passez d'un accord au suivant sans lever d'abord la main et chaque cuivre va
  aussitôt à sa note du nouvel accord, sans trou. La nouvelle note commence un
  instant avant que l'ancienne finisse : un instrument qui lie les notes qui se
  chevauchent fait donc une liaison à cet endroit.
- Ajoutez une note qui n'est pas à un degré d'une touche tenue et les cuivres
  sont répartis à nouveau sur l'ensemble : celui dont la note n'a pas changé
  continue, les autres passent à leur nouvelle note. Il se passe la même chose
  quand une ancienne touche est encore enfoncée un huitième de seconde après une
  nouvelle : elle fait partie de l'accord.
- Relâchez une touche et le cuivre qui la jouait s'arrête ; les autres tiennent.
  Levez toute la main et chaque cuivre s'arrête simplement avec sa touche, même
  si les doigts se lèvent de façon irrégulière. Gardez les autres touches
  enfoncées plus d'un cinquième de seconde et ce cuivre les rejoint, sur sa note
  de ce qui reste.
- La pédale de sustain agit comme sur n'importe quel son : ce que jouait un
  cuivre continue de sonner jusqu'à ce que la pédale remonte. Tant qu'elle est
  enfoncée, un cuivre qui a lâché sa note ne rejoint pas les touches encore
  tenues.

**Son étendue.** Un cuivre échantillonné est muet en dehors des notes sur
lesquelles il a été enregistré : un accord placé haut sur le clavier peut donc
perdre son trombone. **Réglages... ▸ Son étendue** propose les cuivres habituels
par leur nom, ou réglez vous-même sa note la plus grave et la plus aiguë : une
note en dehors est jouée à l'octave la plus proche qui convient.

La **ZONE DE CLAVIER** de chaque instrument est autre chose, et passe en premier :
un cuivre n'entend que les touches de sa zone, et c'est parmi elles qu'il prend sa
note. Pour une section, donnez à chaque cuivre toute la zone où se jouent les
accords.

### Trilles de lèvres

Un trompettiste peut osciller entre deux notes avec les lèvres seules.
**+ Ajouter... ▸ Effet MIDI sur les notes ▸ Intégré ▸ Trille de lèvres** le fait
avec les touches : tenez une touche et tapez-en une plus aiguë. La trompette
glisse vers le haut à chaque tape, puis revient à la touche que vous tenez quand
vous relâchez l'autre, aussi vite ou aussi lentement que vous tapez.

C'est aussi un réglage de Voix, une section en profite donc également :
**Réglages... ▸ Trille de lèvres**.

- **À la main : tenir une touche et en taper une plus aiguë** est celui décrit
  ci-dessus. Dans une section, tenez l'accord et tapez une touche au-dessus : le
  cuivre du haut trille et les autres tiennent. Tenez une seule touche et tous
  les cuivres sont sur cette note : ils trillent donc tous ensemble. Le choisir
  sur un cuivre le règle aussi sur les autres cuivres du son.
- **Tout seul, dès que deux touches sont tenues** oscille entre les deux jusqu'à
  ce que vous en relâchiez une ; c'est pour un instrument solo.
- **Tant que la molette de modulation est levée** est pour une section : l'accord
  est tenu comme un accord, et la molette fait osciller la trompette entre sa note
  et la suivante en dessous dans l'accord. Plus haut, c'est plus rapide, et la
  molette ne va pas plus loin que Voix : elle n'ajoute donc pas de vibrato.
- **Tant qu'on appuie plus fort sur une touche** fait la même chose avec
  l'aftertouch.
- **Vitesse** règle la vitesse des trois derniers.
- **Comment il se joue** est ce qui le fait sonner comme des lèvres. **Deux notes,
  liées** relance l'autre note à chaque fois, et convient à un instrument qui lie
  tout seul, comme une trompette modélisée. **Une seule note, dont la hauteur
  bascule** garde une seule note qui sonne et la déplace vers l'autre hauteur puis
  retour, comme les lèvres font basculer une note sans la relancer. Pour
  **Trumpet - Slurred** de StageRig Sounds (Sounds 1.16 ou plus récent),
  choisissez-le par son nom : les trilles vont jusqu'à une quinte, et votre pitch
  bend n'est pas touché. Pour tout autre instrument, cela se fait avec le pitch
  bend : choisissez jusqu'où porte celui de l'instrument. La plupart portent à
  2 demi-tons, assez pour un trille d'un ton, et votre propre molette porte
  toujours à un ton. Un trille plus large est joué en deux notes.

Les deux notes peuvent être distantes d'une octave au plus. C'est sur un
instrument qui lie les notes qui se chevauchent que cela ressemble le plus à des
lèvres ; un instrument qui réattaque chaque note donne un trille en coups de
langue.

### Chutes et shakes

**+ Ajouter... ▸ Effet MIDI sur les notes ▸ Intégré ▸ Chutes et shakes** met sur
le pitch bend deux choses que font les cuivres :

- **Tirez-le vers le bas et la note tombe** : une descente rapide et liée, demi-ton
  par demi-ton, qui s'éteint jusqu'au silence. Un geste donne une chute, jusqu'au
  bout, même si vous relâchez la touche en tirant. Laissez la molette revenir pour
  la suivante.
- **Poussez-le vers le haut et la note fait un shake** avec une note plus aiguë
  jusqu'à ce que vous laissiez revenir la molette. Plus haut, c'est plus rapide.
  Jouez la note suivante avec la molette toujours levée et le shake passe à
  celle-ci.

Dans une section, placez-le après **Voix** sur chaque cuivre, pour que chacun le
fasse sur sa propre note de l'accord. Les cuivres ne sont jamais exactement
ensemble, comme de vrais musiciens. **Réglages...** contient l'ampleur de la
chute, celle du shake, et la tessiture du cuivre : une chute s'arrête en bas de
celle-ci, et un shake tout en haut va vers la note d'en dessous. La molette
appartient alors à ces deux effets et ne modifie plus la hauteur. Il leur faut un
instrument qui lie les notes qui se chevauchent, comme les cuivres modélisés.

**Big band, un cuivre par note.** Mettez **Big band** puis **Voix** sur chaque
cuivre (Big band d'abord, Voix réglée sur **Sans attente**) : une seule touche
joue tout l'accord harmonisé, et chaque cuivre y prend sa propre note.

### Répartir par canal

Les instruments d'un son entendent tout ce que leur entrée laisse passer, sauf si
un instrument ne prend les notes que **de** certains canaux. Réglez le canal de
l'entrée sur *Tous les canaux*, donnez à chaque instrument son canal, et un seul
son trie les parties de lui-même :

| Instrument | Du canal | Joue |
|---|---|---|
| Basse électrique | Canal 2 | la zone main gauche d'un clavier qui se partage par canal, ou la partie de basse d'un fichier MIDI |
| Nappe | Canal 1 | la main droite, ou les accords du fichier |

C'est ainsi qu'un clavier qui envoie ses zones sur des canaux différents, ou un
fichier MIDI à plusieurs parties sur une piste d'accompagnement, joue plusieurs
sonorités à partir d'un seul son -- sans entrées supplémentaires. Pour en entendre
une depuis le clavier à l'écran, cliquez sur sa ligne : les touches passent à son
canal.

### Un plugin, plusieurs sons : les instruments partagés

*En vidéo :* [One Kontakt, Many Sounds](https://youtu.be/ZuyXexgpQEY) partage un
Kontakt, y met un deuxième piano sur le canal 2, et le joue depuis un nouveau son.

Un plugin comme Kontakt contient plusieurs instruments à la fois, un par canal
MIDI. Tout plugin qui en est capable (SampleTank, un lecteur General MIDI et
d'autres qui se disent multitimbraux) se partage de la même façon. Plutôt que d'en
mettre une copie dans chaque son, chargez-le une fois et laissez chaque son jouer
le canal qu'il veut : un seul Kontakt avec le piano sur le canal 1 et les cordes
sur le canal 2 sert au son de piano, au son de cordes et au son piano et cordes,
et passer de l'un à l'autre ne charge rien.

1. Dans un son, **+ Ajouter un instrument... ▸ Instrument partagé ▸ Nouvel
   instrument partagé**, et choisissez le plugin. Ou bien, pour un plugin déjà
   dans le son, **Instrument partagé ▸ Partager un des instruments de ce son** :
   il devient partagé tel quel, en continuant de jouer, sur le canal vers lequel
   il envoyait (le canal 1 s'il gardait celui d'arrivée).
2. Ouvrez sa **Fenêtre** et mettez-y un instrument sur chaque canal. Dans Kontakt,
   appuyez sur **+ Instrument** et choisissez-en un pour l'ajouter à côté du
   premier. Kontakt démarre chaque instrument en Omni, qui entend tous les
   canaux : donnez donc à chacun le sien. Clic droit dessus dans la liste de
   gauche, **Set MIDI Input ▸ Port A ▸ 1** pour le premier, **2** pour le suivant,
   et ainsi de suite.
3. Dans chaque autre son qui veut l'un d'eux, **+ Ajouter un instrument... ▸
   Instrument partagé ▸ Kontakt 8 ▸ Canal 2**. Chaque canal de ce menu indique
   quels sons le jouent déjà : le piano sur le 1 est donc facile à retrouver.

La ligne affiche *Kontakt 8  [partagé, canal 2]*. Les notes qui l'atteignent sont
l'affaire de la ligne, comme pour tout instrument : zone de clavier, plage de
vélocité, transposition, courbe, canal d'origine, sa chaîne MIDI (un arpégiateur),
et marche ou arrêt depuis une pédale. **VERS LE CANAL** est le canal qu'elle joue.
La sonorité -- l'instrument sur chaque canal, son niveau, son panoramique et ses
effets -- appartient au plugin partagé et se règle dans sa fenêtre, la même dans
tous les sons ; c'est pourquoi le niveau et le panoramique d'une ligne partagée
sont grisés. Plusieurs sons peuvent jouer le même canal : un piano sur le canal 1
peut être dans dix sons et n'est chargé qu'une fois. Une note tenue pendant un
changement de son continue de sonner comme d'habitude.

Les instruments partagés restent chargés quoi que dise **Libérer de la mémoire**,
et jouent sur la première sortie. Les huit boutons rotatifs du clavier agissent
sur les plugins propres à un son, pas sur un plugin partagé : tournez ses
commandes dans sa fenêtre.

Les copies séparées fonctionnent toujours comme avant : **Plugin d'instrument**
ajoute un plugin qui n'appartient qu'à ce son, et vous pouvez en avoir autant que
l'ordinateur en supporte. Une deuxième copie partagée du même plugin est possible
aussi (`Kontakt 8 (2)`), pour séparer par exemple un ensemble orchestral des
claviers.

Quand vous retirez la dernière ligne qui joue un instrument partagé, StageRig
demande si l'instrument partagé part aussi ; gardez-le, et il reste dans le menu
pour plus tard. **Instrument partagé ▸ En retirer un qu'aucun son ne joue** permet
alors de l'enlever. Un son enregistré comme son prêt, ou partagé dans la
bibliothèque communautaire, emporte sa propre copie du plugin, sur le même canal :
il joue donc de la même façon partout.

### Appareils MIDI

*En vidéo :* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) joue un synthé
matériel, envoie des notes vers l'extérieur et rappelle ses patches.

Un appareil MIDI est l'endroit d'où viennent les notes d'un clavier ; ce peut être
aussi celui où vont les notes d'un instrument. Un instrument peut jouer un synthé
matériel, un expandeur, un contrôleur d'éclairage ou un autre ordinateur au lieu
d'un plugin : **+ Ajouter un instrument... ▸ Appareil MIDI**, puis le port. Tout
ce qui vaut pour un instrument vaut encore -- zones de clavier et plages de
vélocité, transposition, courbes, écoute d'un canal, notes tenues pendant un
changement de programme -- et les notes sortent par le port, chacune calée sur le
moment où l'audio de StageRig s'entend. **PANIQUE** lui envoie aussi des note-off.
**Appareil...** sur l'instrument contient ce qui lui est particulier :

- **Port MIDI** -- quel port, s'il change (une autre prise USB, par exemple). La
  ligne de l'instrument devient rouge tant que le port est absent et revient
  d'elle-même après **Options ▸ Entrées ▸ Rechercher les appareils MIDI**.
- **Rappel de patch...** -- la sélection de banque (MSB, LSB) et un numéro de
  programme, envoyés à l'instrument quand le son est sélectionné, sur le canal où
  joue l'instrument. Ainsi, un son appelé *Montage Pad* fait aussi passer le
  Montage sur sa nappe. Laissez une case vide pour ne rien envoyer.
- **Retour audio sur** -- les entrées de l'interface où sont branchées les sorties
  de l'instrument. Ce qu'il joue rejoint alors le son : ses effets, son gain, son
  panoramique et sa sortie, comme un plugin. *Aucun* le laisse aller à la console
  de son côté.

Tant que son audio ne revient pas, la ligne d'un appareil MIDI ne montre que ce
qui atteint l'appareil -- transposition, canaux, zone de clavier et plage de
vélocité, la courbe de vélocité et sa chaîne MIDI, dont **+ Ajouter...** ne
propose alors qu'un effet MIDI ou un envoi -- et une ligne disant que son signal
va de l'appareil à votre table de mixage. **NIVEAU**, **PAN**, **VERS LA SORTIE**
et ses effets apparaissent une fois que **Retour audio sur** désigne les entrées,
car c'est seulement alors qu'il y a dans StageRig un signal sur lequel agir.

### Les actions d'un son : quand il est choisi, et quand on le quitte

**Actions...**, à côté de **+ Ajouter un instrument...**, est ce qui se passe quand
le son change -- le même genre de liste que celle d'une partie de morceau (*En
arrivant à cette partie*), en deux volets :

- **Quand ce son est choisi** -- le chorus d'un pédalier mis en marche ; un ordre
  aux lumières ; le volume d'un synthé matériel (CC 7), envoyé après son patch
  pour qu'il s'applique au nouveau.
- **Quand un autre son prend la suite** -- ce qui est envoyé quand vous quittez le
  son : le chorus du pédalier de nouveau coupé, l'ordre donné à un synthé
  matériel superposé de relâcher toutes ses notes.

Elles se produisent quelle que soit la façon dont le son change : le changement de
programme du clavier, une pédale, la tablette, un morceau ou la set list. Le son
quitté passe d'abord, puis le son choisi. Choisir le son sur lequel vous êtes déjà
refait sa liste *Quand ce son est choisi* (comme un patch est renvoyé), et rien
n'est quitté.

Les instruments sont ce que vous jouez ; les actions sont ce qui se passe quand
vous changez. Un synthé matériel que vous jouez s'ajoute comme instrument
(**+ Ajouter un instrument... ▸ Appareil MIDI**), et son patch se règle sur sa
ligne (**Appareil... ▸ Rappel de patch...**). Les actions servent au reste.

**+ Ajouter... ▸ Envoyer du MIDI à un appareil** ouvre l'éditeur MIDI, celui-là
même qu'utilise l'ordre MIDI d'une partie de morceau. Il s'ouvre sur un
contrôleur, puisque le patch d'un synthé que joue le son se règle sur
l'instrument. Il demande où l'envoyer (**Envoyer à**) et **Quoi envoyer**, et ne
montre que les cases nécessaires à ce choix :

- **Y choisir un son (changement de programme)** -- le **Programme** (1-128, tel
  que l'appareil l'affiche) et, seulement si l'appareil a des banques, **Banque
  MSB** (CC 0) et **Banque LSB** (CC 32).
- **Régler un bouton, curseur ou interrupteur (contrôleur)** -- le numéro de
  **Contrôleur** (7 est le volume, 64 le sustain) et sa **Valeur** (pour un
  interrupteur, 0 arrêt, 127 marche).
- **Jouer une note** -- la **Note** (60 est le do central) et sa **Vélocité** : un
  appui, relâché un dixième de seconde plus tard, pour un pédalier ou un pupitre
  lumière qui réagit aux notes.

La ligne sous les cases dit exactement ce qui va partir, et **Envoyer maintenant**
l'essaie sur l'appareil avant que vous le gardiez. **Envoyer à** liste d'abord les
instruments MIDI du son lui-même (un instrument de type appareil MIDI, ou un
*Envoyer aussi à un appareil MIDI* sur un instrument) : une ligne vers l'un d'eux
part sur son port et son canal, les suit si vous les changez, et disparaît quand
l'instrument est retiré. Viennent ensuite les autres ports MIDI, chacun avec le
canal de votre choix ; un port par lequel jouent déjà les instruments du son
s'atteint plutôt par l'instrument. **Envoyer** sur une ligne la renvoie à tout
moment ; **Modifier...** la change.

Les lignes vers les instruments d'un son partent avec lui dans les sons prêts et
la bibliothèque communautaire. Les lignes vers d'autres ports nomment un port de
votre ordinateur : elles restent donc avec le son dans votre configuration et sont
laissées de côté dans un son prêt ou partagé. Un son peut avoir des actions et
aucun instrument : une entrée qui ne fait que commuter un pédalier.

### La chaîne MIDI d'un instrument

Ce sont les blocs entre les notes de l'instrument et sa sonorité, affichés
au-dessus de ses effets avec un trait de couleur. Ajoutez-les avec le
**+ Ajouter...** de l'instrument :

- **Effet MIDI sur les notes** -- n'importe quel plugin, utilisé pour les notes
  qu'il joue : un arpégiateur, un générateur d'accords, un harmoniseur, un filtre
  MIDI. Ce qu'il produit est ce qu'entend le bloc suivant ; **Fenêtre** l'ouvre
  comme n'importe quel plugin, et ses paramètres peuvent être assignés à des
  boutons. Tous les plugins sont proposés, car un arpégiateur est classé aussi
  souvent parmi les instruments que parmi les effets ; celui qui ne joue pas de
  MIDI ne transmet simplement rien.
- **Envoyer aussi à un appareil MIDI** -- une copie des notes à cet endroit sort
  par un port MIDI, et elles poursuivent leur chemin inchangées. **Appareil...**
  choisit le port, le canal d'envoi (**Sur le canal**, ou *Même canal qu'à
  l'arrivée*), et **Rappel de patch...** : le patch sur lequel il passe quand le
  son est choisi (tout ce qu'il faut lui envoyer d'autre va dans les
  **Actions...** du son, ci-dessus). Un seul clavier peut ainsi jouer un piano en
  plugin et le doubler sur un synthé matériel ; avec l'envoi placé après un
  arpégiateur, le synthé reçoit l'arpège.

Les blocs se suivent de haut en bas ; **▲** et **▼** les réordonnent, la case à
cocher en contourne un (les notes passent à côté), **X** le retire. Un effet MIDI
qui se charge encore, ou qui a planté, est contourné de la même façon.
**PANIQUE** atteint tout ce qui suit un effet MIDI, même si l'effet ne la transmet
pas.

## Splits et superpositions

La zone de clavier et la plage de vélocité sont la base d'un rig de scène.

**Un split** -- basse sous le do central, piano au-dessus :

1. Ajoutez la basse. Réglez **ZONE DE CLAVIER** de la touche la plus grave à `B3`.
2. Ajoutez le piano. Réglez sa **ZONE DE CLAVIER** à partir de `C4`.

**Une superposition** -- piano partout, cordes par-dessus :

1. Ajoutez les deux avec toute la zone de clavier. Les deux sonnent ensemble.
2. Baissez le **NIVEAU** des cordes pour qu'elles restent sous le piano.

**Un changement par vélocité** -- jouer doucement donne une nappe, jouer fort donne
un cuivre :

1. Ajoutez la nappe, réglez **VÉLOCITÉ** de `1` à `80`.
2. Ajoutez le cuivre, réglez **VÉLOCITÉ** de `81` à `127`.

Les notes hors de la plage de vélocité d'un instrument ne l'atteignent jamais ;
les note-off passent toujours : rien ne reste donc bloqué quand vous changez les
plages en tenant un accord.

**La courbe de vélocité** corrige le décalage entre le toucher d'un clavier et la
programmation d'une banque de sons. S'il faut marteler un son pour qu'il parle,
déplacez la courbe vers *plus fort* ; s'il explose au moindre contact, déplacez-la
vers *plus doux*. Les extrêmes de votre jeu ne changent pas, seulement la sensation
entre les deux.

*En vidéo :* [Velocity Curves](https://youtu.be/poY9cXuzvSQ) rend un son plus doux et plus fort avec
la barre, dessine une courbe par points, en tape une, et l'infléchit avec la barre.

**Une courbe par points**, quand une barre ne suffit pas -- un synthé qui atteint
trop tôt son plein volume, un clavier qui n'envoie jamais plus de 110.
**Dessiner...** à côté de la barre ouvre un graphique : ce que vous jouez en
largeur, ce qui est envoyé en hauteur. Appuyez dessus et faites glisser, et la
courbe de la barre devient des points à déplacer ; double-cliquez pour ajouter un
point ou en enlever un. Ou tapez les points, joué puis envoyé, par paires :

    0,0;10,10;60,60;80,75;100,85;127,100

Entre deux points, la vélocité suit une ligne droite ; avant le premier et après
le dernier, elle reste à leur valeur. Deux colonnes collées depuis un tableur
conviennent aussi, ligne de titre comprise. Chaque changement s'entend aussitôt, et
le pointeur sur le graphique montre comment une vélocité est envoyée. Tant qu'une
courbe est dessinée, le bouton indique **Dessinée**, et la barre fonctionne
toujours : elle infléchit le dessin vers plus doux ou plus dur, pour un changement
rapide dans une salle où le clavier semble lourd, sans rien redessiner. Le
graphique montre alors vos points en pointillés et ce qui est envoyé en trait
plein. Commencer un dessin reprend l'inflexion de la barre et remet la barre au
milieu : rien de ce que vous entendez ne saute. **Enlever la courbe dessinée** revient
à la barre seule. **Terminé**, Échap ou un clic à l'extérieur ferme le graphique.
Chaque instrument a la sienne, y compris un synthé externe joué en MIDI, et elle
est enregistrée avec le son.

## Effets

Il y a quatre endroits pour les effets :

- **Par instrument** -- **+ Ajouter... ▸ Effet sur le son** sous un instrument
  place un effet après sa sonorité. L'ordre est : l'instrument, puis ses effets de
  haut en bas, puis son gain et son panoramique.
- **Par son** -- **EFFETS SUR L'ENSEMBLE DU SON** agit sur le mélange de tous les
  instruments du son.
- **Par entrée** -- **Effets d'entrée...** sous la liste des entrées : des effets
  qui appartiennent à l'entrée, pas à un son, si bien que changer de son n'y
  touche jamais. Voir
  [Effets d'entrée](#effets-dentrée--les-mêmes-quel-que-soit-le-son).
- **Partagés par tous les sons** -- la ligne **EFFETS PARTAGÉS** : une réverb
  ou un delay chargé une seule fois, dont chaque son utilise ce qu'il veut. Voir
  [Effets partagés](#effets-partagés--une-réverb-pour-tous-les-sons).

Chaque effet a une case à cocher pour le contourner, **▲** et **▼** pour le
déplacer, **Fenêtre** et **X**. Les effets reçoivent le même MIDI que leur
instrument : les effets calés sur le tempo et ceux pilotés en MIDI fonctionnent
donc.

### Harmonie et Vocodeur : une voix qui suit les touches

Deux effets pour le chant sont intégrés à StageRig. Mettez-en un sur l'entrée audio
d'un micro -- **+ Ajouter un effet > Pour une voix : Harmonie, Vocodeur** -- puis,
dans **Entrées**, réglez **Suit** de cette entrée sur le clavier -- ou l'entrée
audio de la guitare -- dont elle doit suivre les accords. Il ne faut rien d'autre :
aucun plugin à installer, et un son qui les contient, partagé dans la bibliothèque,
s'ouvre sur n'importe quel ordinateur.

Ce qui dit à la voix quelles notes chanter peut être l'une de ces trois choses :

- **Un clavier.** N'importe quelle entrée MIDI : les touches tenues, accords ou
  notes seules, avec sa pédale de sustain.
- **Une guitare, ou tout ce qui est branché sur une entrée audio.** StageRig
  l'écoute et en déduit l'accord : gratté, ou joué une note à la fois avec
  **Gather arpeggios** activé. Voir *Suivre une guitare* plus bas.
- **Une partie du fichier MIDI d'un morceau.** La piste d'accompagnement porte
  l'harmonie, et personne n'a à la jouer. Voir *L'harmonie depuis le fichier MIDI
  d'un morceau* plus bas.

Un clavier et une partie MIDI peuvent être entendus tous les deux à la fois.

**Harmonie** chante avec vous : des copies de votre propre voix, déplacées sur
d'autres notes, qui gardent donc vos voyelles et vos mots. Votre voix passe telle
quelle, sans aucun retard ; les copies arrivent environ 30 ms après elle. Ses
réglages :

- **Harmony notes** -- **The keys held** (une copie sur chaque touche, jusqu'à
  quatre), **Above and below my note** (les notes de l'accord tenu juste au-dessus
  et juste en dessous de celle que vous chantez), **Two above my note**, **Two
  below my note**, **One above my note**, **One below my note**. Ces choix
  déduisent l'harmonie de ce que vous chantez : tenez un accord de do, chantez un
  mi, et **One above my note** chante un sol. Une note de l'accord chantée un peu
  haut ou un peu bas, ou attaquée par en dessous, compte comme cette note, et une
  copie n'est jamais placée à une seconde ou moins de vous.
- **Harmony level** -- les copies, par rapport à votre voix (-3 dB au départ).
- **Dry voice** -- votre propre voix ; tout en bas, on n'entend que les copies.
- **Spread** -- les copies au milieu, ou réparties à gauche et à droite.
- **Hold the last chord** -- les copies restent sur le dernier accord quand les
  touches sont relâchées : vous pouvez jouer un accord, lever les mains et
  continuer à chanter. Désactivé, elles s'éteignent 60 ms après le relâchement des
  touches.
- **Gather arpeggios** -- pour un accord joué une note à la fois. Chaque note jouée
  reste dans l'accord après le relâchement de sa touche : do, mi, sol l'un après
  l'autre font donc un accord de do, comme si les trois étaient tenus. L'accord est
  lâché quand arrive une note qui ne va pas avec lui -- un fa après do, mi, sol
  commence l'accord suivant à partir de ce fa -- ou deux secondes après la dernière
  note. Sur la première note d'un nouvel accord, les copies gardent les notes du
  dernier accord qui sonnent bien avec elle, jusqu'à ce que la deuxième note
  arrive. Désactivé au départ : seules comptent alors les touches enfoncées (ou
  tenues par la pédale).
- **Follow my voice** -- à 100 %, chaque copie bouge avec vous : votre vibrato, vos
  ports de voix et vos petites inflexions, et l'endroit où vous vous posez sur une
  note -- un rien trop haut ou trop bas, jusqu'à un tiers de demi-ton -- si bien
  qu'elle reste à un intervalle juste avec vous et se fond, comme le ferait une
  deuxième voix qui vous écoute. Au-delà de cet écart, les copies restent sur la
  note du groupe plutôt que sur la vôtre. À 0 %, chaque copie est exactement sur sa
  note quoi que vous fassiez -- le son de la correction de hauteur.
- **Humanize** -- chaque copie devient une personne à part entière : un peu en
  retard, d'une quantité différente à chaque mot ; entrant dans chaque mot juste
  sous sa note ; glissant vers la note suivante à son propre rythme ; suivant votre
  vibrato un instant après vous ; avec sa propre dérive lente de justesse et de
  niveau, sa propre attaque et un timbre à elle -- une copie au-dessus de vous est
  un peu plus claire, une copie en dessous un peu plus sombre, comme le sont les
  voix plus aiguës et plus graves. À 0 %, elles sont toutes exactement pareilles.

Dans les choix « my note », les copies continuent de chanter pendant l'instant où
vos mains ont quitté les touches entre deux accords, et quand un accord change
juste avant que vous alliez à sa note, elles vous attendent au lieu de sauter.

L'effet entend une voix à la fois, d'environ F2 à B5. Les consonnes de vos mots
passent aussi dans les copies ; un souffle sans mot à proximité n'y passe pas.

**Vocodeur** est le synthé qui parle : un synthé joue les touches tenues et votre
voix le façonne, bande par bande, si bien que le synthé dit vos paroles. Sans
touche tenue, il est silencieux (seul passe le sifflement des « s » et des « t »,
réglé par **Consonants**). Ses réglages : **Vocoder level**, **Dry voice** (à zéro
au départ), **Consonants**, **Release** (la vitesse à laquelle il s'éteint quand
vous arrêtez de chanter), **Octave** (le synthé une octave ou deux plus bas ou plus
haut) et **Sound**, la sonorité du synthé : **Bright** (le classique qui
bourdonne), **Hollow** (boisé, comme une clarinette), **Strings** (plus épais, un
ensemble), **Organ** (pur et doux) et **Funk lead**, la ligne de synthé parlante du
funk des années 1980 : une note à la fois (la dernière touche enfoncée), glissant
de note en note, avec un tranchant dur. Le pitch bend l'infléchit et la molette de
modulation ajoute du vibrato : jouez-le donc en solo, d'une main. Les autres
sonorités jouent toutes les touches tenues.

**Suivre une guitare.** Réglez **Suit** sur l'entrée audio de la guitare, et les
accords qu'elle gratte sont reconnus et joués comme s'ils étaient tenus sur des
touches : accords majeurs, mineurs, 7, maj7, m7, sus et diminués. Un changement
d'accord est entendu 0,1 à 0,3 s après le coup de médiator : l'harmonie arrive donc
sur l'accord un instant après la guitare ; quand la guitare se tait pendant presque
une seconde, l'accord est lâché (ou gardé, avec **Hold the last chord**). L'effet
entend mieux les accords grattés, en son clair ou légèrement saturé ; les lignes
note à note et les fortes distorsions le perturbent, comme le ferait une basse sur
la même entrée.

**L'harmonie depuis le fichier MIDI d'un morceau.** Un morceau avec une piste
d'accompagnement peut porter lui-même les harmonies, et personne n'a alors à les
jouer. Dans la fenêtre **Parties et piste d'accompagnement...** du morceau, cliquez
sur le son d'une des parties du fichier MIDI et choisissez **L'Harmonie ou le
Vocodeur sur *Vocal mic***. Cette partie est alors silencieuse, et ses notes sont
ce qu'entend l'Harmonie ou le Vocodeur du micro, exactement comme si un clavier les
tenait : des lignes d'harmonie écrites avec **The keys held** (jusqu'à quatre notes
à la fois), ou de simples accords avec **Above and below my note** et les choix du
même genre. La partie peut être une de celles du fichier ou une que vous écrivez
avec **Modifier les notes...**, et elle suit le morceau partout où va la piste --
un saut à une autre partie, une vamp. Elle est calée sur l'horloge de la piste :
elle convient donc aux morceaux joués avec la piste. **Suit** peut rester en plus
sur un clavier : la voix entend alors les deux.

Les deux effets répondent à la pédale de sustain du clavier qu'ils entendent. Leurs
réglages peuvent aller sur des boutons et des pédales comme ceux de tout effet. L'un
comme l'autre fonctionne aussi sur une entrée clavier, joué par les propres touches
de cette entrée -- un instrument harmonisé par lui-même.

### Sidechain : un effet qui écoute autre chose

Certains effets écoutent un deuxième signal en plus du son qui les traverse : un
compresseur qui abaisse les nappes à chaque coup de grosse caisse, un gate qui
n'ouvre un synthé que pendant que la batterie joue, la porteuse d'un vocodeur. Ce
deuxième signal est le *sidechain*. Un effet qui en a un montre un bouton **Side**
sur sa ligne ; appuyez dessus et choisissez ce qu'il entend :

- **Les fichiers audio de la piste d'accompagnement** -- la batterie de la piste
  peut faire plonger les nappes que vous jouez par-dessus ;
- **une autre entrée** -- tout son signal, tel qu'il part vers sa sortie : un
  micro, un pad de batterie, l'autre clavier.

Le bouton porte alors le nom de la source (*< Kick*). **Rien** lui rend le silence.
Beaucoup de plugins ont aussi leur propre interrupteur (*Sidechain*, *External*,
*SC*) qui doit être activé pour qu'ils écoutent ; il se trouve dans la fenêtre du
plugin. Une entrée qui joue après celle qu'elle fait plonger est entendue avec un
bloc de retard -- quelques millisecondes, qu'un compresseur ne remarque pas. Le
choix est enregistré avec le son.

### Effets prêts : un jeu d'effets, gardé tel que réglé

Quand des effets sonnent bien ensemble -- un EQ dans un exciter, un compresseur
dans une réverb -- gardez-les, et ils peuvent aller n'importe où ailleurs en un
seul geste.

*En vidéo :* [Your Own Effects Rack](https://youtu.be/pmDhu2iIB2w) donne des boutons à eux à un EQ et
un exciter, les garde, les met sur la sortie principale et les partage.

- **Pour les garder :** **Garder...** à côté du bouton **+ Ajouter un effet...** de
  la chaîne, ou **+ Ajouter un effet... ▸ Effets prêts ▸ Garder ces effets...**
  (sur un instrument, **+ Ajouter... ▸ Effets prêts**). Donnez-leur un nom et un
  type. Ce qui est gardé, c'est chaque plugin d'effet de cette chaîne, dans
  l'ordre, tel qu'il est réglé à cet instant, avec les boutons et pédales qui
  agissent dessus.
- **Pour les utiliser :** **+ Ajouter un effet... ▸ Effets prêts**, sous le type
  choisi. Ils s'ajoutent après ce que la chaîne contient déjà ; rien n'est
  remplacé. Cela marche de la même façon aux cinq endroits : un instrument, un son
  entier, une entrée, un effet partagé et une sortie.

Un bouton ou une pédale qui a déjà une tâche à cet endroit la garde ; la ligne
d'état le dit, et vous pouvez en régler un autre sous **ASSIGNATIONS MIDI**. Un jeu
dont le plugin n'est pas sur cet ordinateur est grisé et indique ce qu'il lui faut.

Ce sont des fichiers, un par jeu, dans `~/.config/StageRig/My effects/`
(`*.stagerig-effects`). Copiez-en un dans le dossier d'un autre ordinateur et il y
est aussi.

**Le moyen rapide :** dès qu'une chaîne contient un effet, **Garder...** et
**Partager...** se trouvent à côté de **+ Ajouter un effet...**. Partager vous
connecte si nécessaire et ouvre le formulaire de partage pour les effets que vous
avez sous les yeux.

**Les partager, et utiliser les jeux d'autres musiciens.** **+ Ajouter un effet... ▸
Effets prêts ▸ Bibliothèque communautaire...** ouvre la bibliothèque communautaire
sur ses jeux d'effets, dans la même fenêtre que pour les sons :

- **Ajouter à ces effets** récupère le jeu choisi et l'ajoute là où vous avez
  ouvert le menu ; **Garder pour plus tard** le range seulement sous Effets prêts.
- Chaque jeu liste les effets qu'il utilise. Celui que vous n'avez pas est signalé,
  et **Installer ce qu'il faut** récupère ceux qui sont gratuits.
- **Partager ces effets...** partage les effets sur lesquels vous avez ouvert le
  menu, tels qu'ils sont réglés et avec leurs boutons. Il faut une connexion à
  votre compte, un nom, un type et une case cochée disant que vous donnez le jeu à
  tout le monde. **Partager un fichier d'effets...** en partage un que vous avez
  gardé auparavant.
- Un jeu à vous peut y être mis à jour ou retiré par la suite.

**Ouvrir un fichier d'effets...**, dans le même menu, ajoute un fichier
`.stagerig-effects` venu de n'importe où, par exemple téléchargé depuis la page web
de la bibliothèque, et le range sous Effets prêts.

### Boutons à l'écran pour un son et ses effets

Un son, ou n'importe quel jeu d'effets, peut avoir son propre petit panneau : des
boutons et des interrupteurs que vous nommez, chacun tournant un ou plusieurs
réglages des effets, ou des instruments du son, à la fois. Un bouton appelé
*Process* peut monter ensemble l'étagère haute d'un EQ et la quantité d'un
exciter ; un seul interrupteur peut couper les deux effets.

**Boutons à l'écran...** à côté des effets ouvre la fenêtre où on les crée (aussi dans
**+ Ajouter un effet... ▸ Boutons à l'écran...**). Un son en dispose dès qu'il a
un plugin d'instrument, avec ou sans effets :

1. **Nouveau bouton** ou **Nouvel interrupteur**, et donnez-lui un nom.
2. **+ Ajouter un réglage qu'il tourne...** et choisissez un instrument ou un effet
   et l'un de ses réglages, ou le **Marche / arrêt** d'un effet. Ajoutez-en autant
   que le bouton doit en tourner.
3. Réglez les deux extrémités de chaque réglage : où le laisse le bas du bouton, et
   où le laisse le haut. Faites glisser une barre, ou double-cliquez dessus et tapez
   la valeur telle que le plugin l'affiche. Ou bien **Ouvrir leurs fenêtres**, mettez
   le plugin là où doit être une extrémité et cliquez sur **Bas = actuel** ou
   **Haut = actuel**. Une extrémité haute plus basse que l'autre tourne ce réglage
   dans l'autre sens.
4. **Bouton physique ou pédale** lui donne un contrôleur, pour qu'un vrai bouton le
   tourne aussi : appuyez sur **Apprendre...** et bougez la commande, ou choisissez son
   numéro. Sur les effets d'un son ou d'une entrée, c'est le contrôleur de cette
   entrée ; sur les effets d'une sortie ou d'un effet partagé, il fonctionne depuis
   n'importe quel clavier, comme le volume d'une sortie.
5. Pour un interrupteur, **Chaque appui le bascule** convient à une pédale ou à un
   bouton-poussoir qui remonte tout seul : un appui l'allume, le suivant l'éteint. La
   case se coche d'elle-même quand vous donnez à un interrupteur la pédale de sustain
   (CC 64) ou ses voisines. Sans elle, l'interrupteur n'est en marche que tant que le
   contrôleur est enfoncé, ou au-delà de la moitié sur une molette. Une pédale qui
   actionne un de ces interrupteurs ne tient plus les notes dans ce son.

**Apprendre : donner à toute chose un vrai bouton, une pédale ou une touche.** C'est
partout pareil. Faites un **clic droit** sur un bouton ou un interrupteur à l'écran, sur le
niveau d'un instrument ou le volume d'une sortie et choisissez **Apprendre...**, ou appuyez sur
**Apprendre...** à côté d'une tâche de pédale ou d'une partie de morceau. Une petite fenêtre
s'ouvre et attend : bougez la commande voulue. La fenêtre dit ce qu'elle a entendu, et rien ne
change avant **OK**.

- **Jusqu'où cela va.** La fenêtre le dit : ce son seulement, tous les sons de cette entrée,
  partout, ou tant qu'un morceau est en place. Quand d'autres sons de l'entrée ont un bouton à
  l'écran du même nom, vous choisissez : **Dans ce son seulement**, ou dans tous à la fois.
- **Quand la commande sert déjà.** La fenêtre dit ce qu'elle fait déjà. Si les deux peuvent
  marcher, choisissez si elle fait les deux ou seulement la nouvelle chose. Sinon, la fenêtre dit
  ce qui s'arrêtera.
- **Quand elle ne convient pas** (la molette de pitch, ou une commande d'un autre clavier), la
  fenêtre dit pourquoi et continue d'attendre.
- **Un des huit boutons physiques** tourne toujours l'instrument que vous jouez. Si votre bouton à
  l'écran tourne un seul réglage d'un seul instrument, un bouton propose de mettre ce réglage sur
  le bouton physique, dans tous les sons avec cet instrument.
- **Oublier** enlève la commande.

Le numéro de la commande s'affiche dans le coin du bouton.

Un bouton muni d'un contrôleur figure aussi sous **CONTRÔLES ▸ Ce son**, après les
assignations du son. Double-cliquez sur sa ligne pour ouvrir le bouton ;
**Retirer** à cet endroit enlève le contrôleur et laisse le bouton.

Quand vous partagez un son, un jeu d'effets ou un morceau dans la bibliothèque
communautaire, les contrôleurs que vous avez donnés à ses boutons, et ses
assignations MIDI qui les utilisent, sont laissés de côté, puisque le clavier d'un
autre musicien en a d'autres. La molette de modulation, le souffle, la pédale de
contrôle, l'expression, le pitch bend, la pression et les pédales partent avec lui.
Votre propre configuration et les sons que vous gardez les ont tous.

Un interrupteur qui active et coupe un effet montre toujours l'état de l'effet, même
quand c'est sa propre ligne ou une pédale qui l'a changé. Un bouton sur un réglage à
quelques positions nommées montre celle où il est : le bouton de vibrato d'un orgue
affiche V1, C1, V2, C2, V3 ou C3.

Les boutons se trouvent ensuite dans un cadre sous les effets. Sous chacun est
indiqué ce qu'il tourne, l'effet et le réglage, et en pointer un éclaire les effets
qu'il tourne. Ils sont enregistrés avec votre configuration, et **Garder ces
effets...** les garde avec les effets : un jeu que vous ajoutez ailleurs arrive donc
avec son panneau. (Un bouton qui ne tourne qu'un instrument reste avec le son,
puisque le jeu part sans ses instruments.)

**setBfree** n'a aucun réglage qu'un hôte de plugins puisse normalement voir : il se
joue uniquement par contrôleurs MIDI. StageRig lui en donne 34 à lui : les tirettes
des deux claviers et du pédalier, la vitesse de la Leslie, la percussion, le vibrato
et le chorus, l'overdrive, la réverb et la pédale d'expression. Ils sont listés
partout où le sont les réglages des autres plugins : les boutons d'un clavier peuvent
donc être ses tirettes, et un seul interrupteur peut commander à la fois sa Leslie et
un autre effet.

Les boutons du panneau d'un son sont aussi sur la tablette : dans **Sons**, sous le
niveau, le panoramique et la page de boutons du clavier, avec le titre **Effets** pour
les effets du son lui-même ou *Effets de <instrument>* pour ceux d'un instrument. Un
interrupteur y est un bouton à toucher.

D'autres curseurs du pupitre viennent des effets autour du son :

- **Effets partagés.** Chacun a un curseur à côté du niveau et du panoramique, à son
  nom (*Quantité de Reverb*) : ce que ce son en utilise.
  Le « plus de réverb » que demande le chant.
- **Effets d'entrée.** Les boutons des effets propres à une entrée (le Gate, le
  Compress, le De-ess d'une tranche de chant) sont sous cette entrée, avec le titre
  **Effets d'entrée**, repliés jusqu'à ce que vous touchiez le titre : on les règle à
  la balance, puis on n'y touche plus. Replié, le titre indique combien de ses
  interrupteurs sont à l'arrêt : rien de coupé ne se cache donc à votre insu.
- **Les boutons propres à un effet partagé** (la longueur d'une réverb) sont ceux de tout le
  groupe : ils ne figurent donc qu'une fois, sous toutes les entrées, et seulement
  quand vous le demandez.

N'importe quel titre replie ses boutons d'un toucher, et chaque tablette retient les
siens. Pour garder un jeu de boutons complètement hors des tablettes, décochez
**Afficher ces boutons sur la tablette** dans la fenêtre où on crée les boutons
(**Boutons à l'écran...**). Ceux d'un son et d'une entrée sont cochés par défaut ; ceux d'un
effet partagé sont décochés. Les boutons d'une sortie ne sont jamais sur la tablette :
personne ne devrait pouvoir toucher au limiteur général depuis un pupitre.


### Effets d'entrée : les mêmes quel que soit le son

Certains effets appartiennent à ce que vous branchez plutôt qu'à un son : le noise
gate devant un ampli guitare, le compresseur d'un micro de chant, une cabine rotative
que vous commandez à la pédale quel que soit l'orgue qui joue. Sélectionnez l'entrée
et appuyez sur **Effets d'entrée...** sous la liste des entrées (le bouton indique
combien il y en a).

- **Sur une entrée audio**, ils viennent **en premier** : le signal les traverse, puis
  passe par le son que vous avez choisi. Mettez le gate ici, et l'ampli dans les
  sons.
- **Sur un clavier**, ils viennent **en dernier** : tout ce que joue le clavier, dans
  n'importe quel son, les traverse.
- **Un changement de programme n'y touche jamais.** Ils restent chargés, un effet que
  vous avez coupé reste coupé, et les répétitions d'un delay se poursuivent dans le
  son suivant.

Chaque effet est une carte, dans l'ordre où le son les traverse. Sa case le met en
marche ou à l'arrêt, **Ouvrir** montre la fenêtre du plugin, et faire glisser la
carte la déplace vers le haut ou le bas. Clic droit dessus, ou **...**, pour le reste.

Pour en commuter un avec une pédale, choisissez-y **Le commuter avec une pédale ou un
bouton : Apprendre...** et appuyez sur la pédale : chaque appui met alors l'effet en
marche ou à l'arrêt, et la carte dit quelle pédale le fait. Pour un bouton sur un de
ses réglages, faites un bouton à l'écran (**Boutons à l'écran...**), puis clic droit
dessus et **Apprendre...**. **Plages des pédales...**, en bas, montre dans un tableau
toutes les pédales et tous les boutons de ces effets, et jusqu'où chacun déplace son
réglage. Ce que ces commandes prennent est absorbé à cet endroit (sauf si **Laisser
passer** est coché) : une pédale qui contourne le gate n'atteint donc pas aussi le son.

### Effets partagés : une réverb pour tous les sons

*En vidéo :* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) met en place une seule réverb pour une guitare et un piano.

Une réverb dans chaque son, c'est une réverb chargée pour chaque son, et une réverb
qui s'arrête net quand vous changez de son. Un **effet partagé** est chargé une
seule fois pour toute la configuration, et chaque son dit combien il en utilise.

1. Sous les effets d'un son, la ligne **EFFETS PARTAGÉS** a **+ Ajouter un effet
   partagé...**. Choisissez l'effet : une réverb, un delay, ou n'importe quel autre
   que vous avez. Il prend le nom de l'effet.
2. **Effets partagés...** sur la même ligne (aussi sous **Options ▸ Audio et
   synchro**) contient ses réglages, et permet d'en ajouter d'autres. StageRig règle
   l'effet 100 % traité (son niveau direct coupé, ou son mix à 100 %) : le son direct
   vient toujours du son lui-même, et un effet partagé qui le laisse passer ne fait
   que rendre le son plus fort. La ligne en bas de la fenêtre le dit ; là où elle
   indique que le niveau direct du plugin n'a pas été trouvé, réglez-le dans la
   **Fenêtre** du plugin. **Joue sur** choisit la seule sortie où il joue ;
   **Niveau** est le niveau de l'effet sur cette sortie, pour tous les sons. La
   plupart des réverbs ont un niveau d'effet assez bas : une fois la partie directe
   coupée, StageRig met donc d'abord **Niveau** à 12 dB pour compenser ;
   baissez-le si l'effet est trop présent partout.
3. Le son où vous étiez utilise aussitôt le nouvel effet : vous l'entendez dès que
   vous jouez. Aucun autre son ne l'utilise tant que vous ne le demandez pas : dans
   chaque son, la ligne **EFFETS PARTAGÉS** a une case et un curseur pour chacun.
   Cochez la case et ce son l'utilise ; le curseur dit combien. Décochez-la et le son
   s'en passe, en gardant la quantité pour la prochaine fois.

Pas de réverb sur un son ? Regardez d'abord sa ligne **EFFETS PARTAGÉS** : une case
vide veut dire que ce son ne l'utilise pas. Cochez-la. Un effet partagé encore sans
plugin n'est pas sur la ligne : il est dans [la table de mixage](#la-table-de-mixage),
avec **Choisir un effet** et **Retirer...**.

Changer de son ne charge rien, et la queue de la réverb continue de sonner sous le son
suivant. Jusqu'à huit effets partagés -- un hall, une plate, un delay au tempo.

Pour le mettre sur une entrée quel que soit son son -- une voix qui veut toujours la
réverbération --, montez son bouton sur cette entrée dans
[la table de mixage](#la-table-de-mixage).

Une pédale ou un bouton change la quantité qu'un son utilise depuis **CONTRÔLES ▸ Ce
son** : la liste des cibles contient **Quantité de Reverb**, avec **Marche / arrêt**
pour une pédale et **Niveau** pour un bouton.

## Assignations MIDI : boutons et pédales

*En vidéo :* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) associe une pédale
interrupteur, une pédale d'expression et des boutons.

Une assignation envoie un message de contrôleur à un paramètre de plugin. Un CC est un
numéro de contrôleur MIDI : ce qu'envoie une pédale ou un bouton ; « contrôleur 74 »
veut donc dire CC 74. Les assignations appartiennent au son : le même bouton peut donc
faire des choses différentes dans des sons différents. Les colonnes du tableau sont
**Contrôleur**, **Instrument / effet**, **Paramètre**, **Min**, **Max** et **Laisser
passer**.

**Pour en créer une :**

1. Choisissez la cible dans la première case (elle liste les instruments et les effets
   de ce son).
2. Choisissez le paramètre. On peut chercher dans la liste : tapez une partie du nom et
   utilisez les flèches. Voir la remarque sur Kontakt plus bas.
3. Appuyez sur **Apprendre MIDI** et bougez la commande sur votre clavier. La source
   apparaît à côté du bouton.
4. Réglez **Min** et **Max** si vous voulez limiter la plage. Les intervertir (min plus
   haut que max) inverse la commande.
5. Cochez **Laisser passer** pour envoyer *aussi* le message d'origine au plugin.
   Cochez **Chaque appui l'inverse** pour un pad ou une pédale sur un réglage de type
   interrupteur -- l'overdrive d'un orgue, un chorus : chaque appui (le contrôleur
   dépassant la moitié) bascule le réglage entre **Min** et **Max**, et relâcher ne
   fait rien. Sans cela, le réglage suit le pad, et revient donc dès que le pad est
   relâché.
6. Appuyez sur **Ajouter**.

Un bouton ou un interrupteur que vous avez créé pour le son lui-même s'associe là où il
est : faites un clic droit dessus et choisissez **Apprendre**. Voir [Boutons à l'écran](#boutons-à-lécran-pour-un-son-et-ses-effets).

**Utiliser le dernier bougé** est souvent plus rapide : ouvrez la fenêtre du plugin,
bougez le bouton qui vous intéresse, appuyez sur le bouton, et StageRig sélectionne ce
paramètre.

**Une pédale pour une couche ou un effet.** La liste des paramètres commence par la
chose elle-même, avant tout paramètre de plugin : **Marche / arrêt (pédale enfoncée =
marche)**, **Marche / arrêt, basculé à chaque appui** et, pour un instrument,
**Niveau**. Assignez une pédale à l'entrée *basculé à chaque appui* de la couche de
cordes et chaque appui fait entrer les cordes ou les retire ; assignez une pédale
d'expression à leur *Niveau* et la pédale est leur fader. Cela marche aussi pour chaque
effet : une pédale peut donc être le bypass du delay. Aucun plugin n'est nécessaire : un
synthé matériel ou le lecteur General MIDI peut être commuté de la même façon.

**Un bouton, plusieurs choses.** Un contrôleur peut figurer dans autant de lignes que
vous voulez, chacune avec sa cible et sa plage : un bouton qui ouvre le filtre de la
nappe pendant qu'il ferme celui de la basse (Min et Max intervertis sur la deuxième
ligne), ce sont deux lignes avec le même contrôleur. C'est une macro.

Pour changer une assignation, sélectionnez-la dans le tableau : **Min**, **Max** et
**Laisser passer** agissent au fur et à mesure ; un contrôleur, une cible ou un
paramètre différent demande **Mettre à jour**. **Retirer** supprime celle qui est
sélectionnée.

La ligne au-dessus du tableau, *Boutons physiques 1-8 : ...*, dit ce que tournent dans
ce son les huit boutons rotatifs du clavier, avec un bouton **Boutons physiques** pour le changer.
Ceux-ci suivent la disposition Boutons physiques de l'instrument : l'un d'eux ne peut donc pas être
appris comme assignation. StageRig le dit, et le tableau marque une ligne *pris par le
bouton physique N*.

**Suggérer...** propose tout un ensemble d'un coup. Si vous avez enregistré un modèle
pour ce plugin, c'est lui qui est proposé ; sinon, les noms des paramètres sont comparés
aux contrôleurs General MIDI Level 2 (74 coupure du filtre, 71 résonance, 73/75/70/72
attaque, decay, sustain et release, 76/77 vitesse et profondeur du LFO, 7 volume,
10 panoramique, 91 réverb, 93 chorus, 94 désaccord, 5 portamento, 12 drive, 13 mix du
delay). Décochez ce que vous ne voulez pas et appuyez sur **Ajouter la sélection**.
**Enregistrer le modèle** garde les assignations actuelles comme choix par défaut de ce
plugin pour les futurs sons.

**Remarque sur Kontakt et les plugins du même genre.** Certains plugins listent d'abord
des centaines d'entrées `(ch 1) CC nn`. Ce sont les contrôleurs MIDI que le plugin
écoute, un par canal ; le sélecteur montre d'abord le canal sur lequel joue votre entrée
et range les autres derrière une option à activer. En assigner un revient à envoyer ce
contrôleur au plugin. Pour un bouton que le plugin ne liste pas, servez-vous de
**Utiliser le dernier bougé**, ou de l'automation hôte propre à Kontakt (Automation ▸
Host Automation, faites glisser un des emplacements d'automation de Kontakt sur le
bouton) et assignez à ce paramètre `#NNN`.

## Claviers : boutons rotatifs, touches de commande, écrans et lumières

Une assignation (ci-dessus) lie un contrôleur à un paramètre, dans un son. Ici, c'est
l'inverse : les boutons rotatifs du clavier suivent ce que vous êtes en train de jouer.
Huit boutons rotatifs tournent les paramètres de l'instrument en jeu, un bouton-poussoir
passe à la page de huit suivante, un autre à l'instrument suivant du son, et deux autres
font défiler les sons. Un clavier avec un écran montre le son et ce qu'est chaque bouton
rotatif ; un clavier avec des lumières montre quelles touches jouent quoi.

**Les types de commande, et à quoi sert chacun :**

| Où | Ce que cela dit | Pour |
|---|---|---|
| **CONTRÔLES ▸ Partout, et chaque clavier** | La tâche d'une pédale ou d'un bouton ; sur un clavier en MIDI simple, quel contrôleur est chaque bouton rotatif | Le rig, ou ce clavier, dans tous les sons |
| Le bouton **Boutons physiques** d'un instrument | Ce que les huit boutons rotatifs tournent dans le plugin, par pages | Le plugin, dans tous les sons qui l'ont, sur n'importe quel clavier -- et la vue Scène et la tablette montrent la même page |
| **CONTRÔLES ▸ Ce son** | Une pédale, une molette ou un curseur vers un paramètre (une assignation MIDI), et les contrôleurs associés aux boutons propres au son | Ce son seulement |
| Clic droit sur un bouton dans le cadre d'un son ▸ **Apprendre** | Le contrôleur qui tourne ce bouton ou actionne cet interrupteur (voir [Boutons à l'écran](#boutons-à-lécran-pour-un-son-et-ses-effets)) | Ce son, ou tous les sons de l'entrée qui ont un bouton de ce nom |

**Ce que tournent les boutons.** Chaque instrument a des pages de huit boutons, établies
à partir d'une de ces trois sources, essayées dans cet ordre ; la première qui donne des
pages l'emporte :

1. **Votre propre disposition.** Un fichier dans le dossier `Knob layouts` à côté des
   réglages de StageRig, choisi sur l'instrument (dans la fenêtre Boutons physiques,
   **DISPOSITION : La vôtre : ...**) : des pages de huit boutons, chacun désignant un
   paramètre par son identifiant (et par son nom, pour qu'un plugin qui renumérote ses
   paramètres corresponde encore), avec si vous voulez un nom court pour l'écran du
   clavier. Les pages automatiques en deviennent une dès que vous changez quoi que ce
   soit dans la fenêtre Boutons physiques : la plupart des vôtres commencent donc par le cas 2 ou 3
   et sont ensuite modifiées.
2. **Les pages du fabricant.** Un plugin dont le fabricant a disposé les boutons pour les
   claviers Native Instruments (« NKS ready » : Super 8, le BBC Symphony Orchestra de
   Spitfire, les instruments SWAM d'Audio Modeling, Arturia, u-he et bien d'autres) a
   cette disposition dans les fichiers de presets NKS que son installateur a placés sur
   le disque. StageRig lit les pages dans ces fichiers -- leurs noms, leurs paramètres et
   leurs libellés -- et fait correspondre chaque bouton au paramètre du plugin qui tourne,
   par identifiant, puis par nom. Aucun logiciel Native Instruments ni aucun clavier
   Komplete Kontrol n'intervient : les boutons de n'importe quel clavier s'en servent.
   StageRig cherche les presets à son démarrage (sous Linux, aussi dans les préfixes Wine
   où tournent les plugins Windows) : un plugin installé plus tard a donc ses pages au
   démarrage suivant. Un bouton dont le paramètre ne peut pas être retrouvé avec certitude
   est laissé de côté plutôt que deviné.
3. **Automatique.** Tout le reste reçoit une première page, *Façade*, avec les paramètres
   qu'un musicien cherche sous la main, trouvés par leur nom dans cet ordre -- d'abord ce
   qui définit l'instrument : drawbars (autant qu'il en tient), cutoff, filter freq,
   frequency, resonance, Leslie, rotary, percussion ; puis l'enveloppe : attack, decay,
   sustain, release ; puis drive, reverb, delay, chorus, tone, bright, mix, vibrato,
   tremolo, rate, depth -- complétés jusqu'à huit par les premiers paramètres continus du
   plugin ; puis *Paramètres 2, 3...* : tous les autres paramètres automatisables, huit
   par huit, jusqu'à seize pages. Tout ce qui s'appelle *bypass* et les paramètres de
   remplacement, un par contrôleur, que publie un VST3 sont laissés hors de toutes les
   pages ; les interrupteurs et les paramètres à deux positions ne sont pas sur la façade
   et viennent sur les pages suivantes, et il en va de même, dans la recherche par nom,
   des boutons d'une section compresseur, limiteur, EQ ou gate : l'*attack* d'un effet
   n'est pas celle de l'enveloppe, et la tourner avec l'effet coupé ne change rien à ce
   que vous entendez.

Les pages sont celles du plugin, pas celles du son : les mêmes dans tous les sons qui
l'ont, sur n'importe quel clavier, et la vue Scène et la tablette montrent la page où sont
les boutons du clavier. Dans un son à plusieurs instruments, les boutons commencent sur
celui qui a une disposition à vous, sinon sur un qui a les pages du fabricant, sinon sur
le premier ; **Instrument suivant** (ou les boutons de la vue Scène) les fait avancer.

Un plugin qui publie des noms de paramètres inutilisables -- certains plugins Windows
exécutés par Wine nomment tous leurs paramètres `<unassigned>` -- reçoit des pages
automatiques de huit boutons `<unassigned>`, car sa liste ne permet rien de mieux. Le
remède est une disposition à vous : ouvrez sa fenêtre Boutons physiques, cliquez sur un bouton,
appuyez sur **Le choisir dans la fenêtre du plugin** et bougez la commande dans la fenêtre
du plugin, puis donnez-lui un nom court ; une fois suffit, pour tous les sons qui ont ce
plugin.

**Vos claviers.** **Options ▸ Entrées ▸ Vos claviers...** liste tous les claviers depuis
lesquels jouent vos entrées, avec la façon dont StageRig leur parle et ce que cela
apporte : les noms sur son écran, ses touches éclairées, ses boutons qui fonctionnent tout
seuls. StageRig parle à un clavier de la manière la plus standard à laquelle il répond --
MIDI-CI, le standard MIDI 2.0, quand il y répond ; sinon le protocole de son fabricant, là
où StageRig le connaît ; sinon le MIDI simple, que parle tout clavier -- et il n'y a rien à
choisir. Les choix proposés ici concernent le clavier, pas un son : **MIDI simple** -- ses
touches, ses pédales et les boutons associés seulement, et StageRig ne lui envoie rien ;
cochez-le pour un clavier qui se comporte mal quand StageRig lui parle (un Komplete Kontrol
MK1 commence en MIDI simple, puisque StageRig lui parle d'une façon qu'il a découverte
lui-même) -- et, pour un clavier qui parle MIDI 2.0, **Entendre en MIDI 1.0**. Ce que font
ses pédales et ses boutons n'est pas ici : c'est dans **Pédales et boutons**, avec les
tâches propres au clavier sous son nom, et dans la fenêtre **Boutons physiques** de chaque
instrument. **Copier le rapport** met dans le presse-papiers ce que StageRig sait de vos
claviers et de vos ports MIDI, et ce qu'ils lui ont dit dernièrement, à coller dans un
message quand quelque chose ne marche pas.

**Associer les boutons rotatifs d'un clavier.** Seul un clavier en MIDI simple dont les
boutons rotatifs envoient des contrôleurs en a besoin ; pour un clavier auquel StageRig
parle, ils fonctionnent déjà, et l'onglet Partout du panneau Contrôles le dit à la place
sous le nom du clavier. Pour les autres, la section du clavier y liste ses huit boutons
rotatifs au-dessus des tâches de ses boutons-poussoirs. Appuyez sur **Apprendre** et
tournez le bouton. Cochez **Les boutons sont sans fin** pour des boutons qui tournent sans
butée et envoient des pas (autour de 64) plutôt qu'une position. Ce que vous associez est
gardé avec l'entrée, dans le fichier de configuration. Un bouton associé n'atteint plus les
instruments comme contrôleur, et n'est jamais une assignation MIDI : **Apprendre MIDI**
dans les assignations le dit si vous en tournez un.

**Partout, et chaque clavier.** Le deuxième onglet du panneau Contrôles (aussi
**Options ▸ Entrées ▸ Pédales et boutons...** et **Pédales...** dans le panneau des
morceaux, qui y mènent) réunit toutes les tâches des pédales et boutons en une liste,
chacune avec **Apprendre** et **Oublier** : **Morceau suivant** et **Morceau précédent**
pour la set list ; **Partie suivante / fin de vamp** et **Lancer / arrêter la piste** pour
le morceau ; **Taper le tempo** ; **Enregistrer, lire, arrêter** et **Effacer la boucle**
pour la boucle ; **Accordeur marche / arrêt** ; le volume de chaque sortie ; et, pour chaque
clavier, **Son suivant**, **Son précédent**, **Page de boutons suivante**, **Page de
boutons précédente**, **Instrument suivant**, **8 sons suivants** et **8 sons précédents**.
Les tâches du rig fonctionnent depuis une pédale de n'importe quel clavier, dans tous les
sons ; celles d'un clavier lui sont propres et, sur un clavier auquel StageRig parle,
peuvent être l'un de ses propres boutons. **Son suivant** passe par-dessus les sons vides.
**8 sons suivants** va aux huit suivants (8–15 après 0–7) qui contiennent quelque chose, à
la même place parmi eux si celle-ci est occupée, sinon au premier qui l'est : pratique pour
une longue set list.

**Appris.** Le troisième onglet réunit chaque bouton, pédale et touche à qui l'on a donné quelque
chose à faire, avec ce qu'il fait et où. **Changer...** donne cette tâche à une autre commande, et
**Oublier** l'enlève. Une commande qui fait la même chose dans plusieurs sons tient sur une ligne :
**Afficher** l'ouvre sur ces sons.

**Quand un bouton n'est pas là où est la valeur.** Un bouton ou un fader qui envoie sa
position (pas un bouton sans fin) est souvent ailleurs que ce qu'il tourne : vous avez
changé de son ou de page de boutons, ou bougé la valeur à l'écran ou sur la tablette.
Tourné tel quel, il ferait sauter la valeur. **Bouton décalé de la valeur**, sous
**BOUTONS ET FADERS** dans la même liste, dit ce qui se passe à la place :

- **Rattrapage** (le premier choix, et celui de tout rig tant que vous ne le changez pas) :
  rien ne change jusqu'à ce que le bouton atteigne la valeur ou la dépasse ; à partir de là,
  il la tient. Pendant qu'il attend, la valeur du bouton indique **monter à 64%** ou
  **baisser à 64%** sur l'écran du clavier, dans la vue Scène et sur la tablette, et le
  cadran de la vue Scène porte une marque ambre là où est le bouton.
- **Échelle** : le bouton agit aussitôt et l'écart se referme à mesure que vous le tournez,
  si bien que bouton et valeur se rejoignent en bout de course.
- **Saut** : la valeur va là où est le bouton, comme avant.

Chaque clavier peut avoir son propre choix (**Son bouton décalé de la valeur**, sous son
nom), ou suivre celui du rig. Cela couvre les huit boutons rotatifs d'un clavier, les
assignations MIDI d'un bouton ou d'un fader vers un paramètre, le niveau d'un instrument ou
celui d'un départ, et la pédale de volume d'une sortie. Les interrupteurs (la vitesse lente
et rapide d'une Leslie, un effet activé ou coupé), les molettes et l'aftertouch passent
toujours directement. Les boutons et cadrans à l'écran ne sont jamais retenus. Un bouton
qui tient la valeur la lâche quand autre chose la bouge, et attend de nouveau.

**La fenêtre Boutons physiques.** Le bouton **Boutons physiques** d'un instrument montre les huit boutons
rotatifs sous forme de huit cases, dans l'ordre où ils se trouvent sur n'importe quel
clavier, chacune avec le paramètre qu'il tourne, sa valeur, et une barre montrant à quelle
hauteur il est ; la case d'un bouton que vous tournez sur le clavier s'éclaire. La
disposition appartient au plugin : tous les sons qui ont ce plugin l'utilisent. Il faut un
clavier auquel StageRig sait parler : un Komplete Kontrol (S MK1, MK2, MK3, A ou M), un
Launchkey MK4, n'importe quel clavier MIDI 2.0, ou un clavier dont vous avez associé les
huit boutons dans le panneau Contrôles (**Partout, et chaque clavier**) ; ceux qui ont un
écran affichent les noms et les valeurs.

- **DISPOSITION** dit ce que suivent les boutons. **Automatique**, ce sont les pages du
  fabricant, pour un plugin qui en a, ou sinon les choix de StageRig (les boutons de la
  façade), puis tous les paramètres, huit par huit. Changez quoi que ce soit et la
  disposition devient **la vôtre**, enregistrée au fur et à mesure, et Automatique reste
  là pour y revenir. Un plugin qui contient plusieurs instruments (Kontakt) peut avoir une
  disposition par instrument, et chaque son choisit celle de l'instrument qu'il a chargé.
- **Pages** : des onglets en haut, ou une liste quand il y en a beaucoup. **+ Page** en
  ajoute une ; son nom est ce que font défiler les touches de page du clavier.
- **Un bouton** : cliquez sur sa case, puis choisissez le paramètre en dessous -- on peut
  chercher dans la liste -- ou appuyez sur **Le choisir dans la fenêtre du plugin** et
  bougez la commande dans la fenêtre du plugin. Donnez-lui un nom court pour l'écran si
  celui du plugin est long. **Effacer** le vide. **En faire un interrupteur** est pour une
  commande marche ou arrêt plutôt qu'une plage : elle quitte les boutons et rejoint les
  interrupteurs de l'instrument (ci-dessous).
- **Interrupteurs** (son propre onglet) : les commandes marche/arrêt de l'instrument, dans
  l'ordre où elles sont affichées, celles que vous voulez le plus en premier. Un
  interrupteur ne prend aucun des huit boutons rotatifs du clavier. Dans la vue Scène, les
  interrupteurs sont à côté du nom de l'instrument, verts quand ils sont en marche ; sur la
  tablette, ils forment une rangée de grands boutons au-dessus des boutons rotatifs.
  Ajoutez-en un depuis la liste des commandes du plugin, ou appuyez sur **Le choisir dans
  la fenêtre du plugin** puis actionnez-le là -- c'est le moyen de trouver les
  interrupteurs d'un instrument Kontakt, que Kontakt présente comme des plages. Nommez-le,
  déplacez-le **Plus tôt** ou **Plus tard**, ou choisissez **Retirer**. La même chose est à
  un clic droit dans la vue Scène : sur un bouton rotatif, **En faire un interrupteur** ;
  sur un interrupteur, **Avancer**, **Reculer**, **Le retirer des interrupteurs**.
- **Couleurs des touches** (l'autre onglet) : des suites de touches avec une couleur et un
  nom, comme des keyswitches, les pads d'un kit de batterie, ou l'étendue d'un instrument
  échantillonné. Les notes sont celles qu'entend le plugin (**C1**, **F#2**, ou un numéro) :
  elles restent donc justes quelle que soit la transposition de l'instrument.
- La ligne du bas dit quels claviers affichent ou tournent ces boutons, et quelles pédales
  ce son assigne au plugin, pour que les deux types de commande n'aient jamais de mystère
  l'un pour l'autre.

**Partager une disposition.** **Partager... ▸ Exporter cette disposition, pour la
partager...** écrit la disposition dans un fichier (`*.stagerig-controls`). Toute personne
qui a le même plugin peut la récupérer avec **Partager... ▸ Importer une disposition
partagée par quelqu'un...**. Le même menu contient **Renommer cette disposition...** et
**Supprimer cette disposition**, qui remet les boutons en automatique et ne peut pas être
annulé. **Retirer la page** enlève une page de boutons, et **+ Touches** dans les couleurs
des touches ajoute une zone de touches. Le fichier contient les noms des paramètres du
plugin en plus de leurs identifiants : il fonctionne donc sur un autre ordinateur. Vos
dispositions sont des fichiers dans le dossier `Knob layouts` à côté des réglages de
StageRig, et un fichier déposé là devient une disposition en quelques secondes, sans
redémarrage ; un fichier modifié à la main est relu de la même façon.

**Les lumières.** Sur un clavier avec guide lumineux, les touches de chaque instrument sont
éclairées faiblement dans sa propre couleur : un split apparaît en deux couleurs, et les
touches qui ne jouent rien restent éteintes. Les suites de touches d'une configuration sont
éclairées par-dessus à pleine intensité. Quand le morceau est transposé ou que la
transposition en direct est active, les lumières se déplacent avec : elles marquent donc
toujours les touches à enfoncer.

**Les claviers auxquels StageRig parle.** Tout clavier peut être associé comme ci-dessus.
Ceux-ci sont en plus pilotés directement, et sont trouvés dès qu'on les branche, même en
plein concert :

| Clavier | Ce qu'il fait | Remarques |
|---|---|---|
| Novation Launchkey MK4 (et Mini MK4) | Ses encodeurs tournent les boutons sans association. Son écran montre l'entrée, le son et la page, et le nom et la valeur de chaque bouton quand vous le tournez. Ses touches de commande et ses pads peuvent être associés. | Conçu d'après le guide du programmeur publié par Novation. Trouvé tout seul ; **MIDI simple** dans **Vos claviers** le désactive pour un clavier donné. |
| Native Instruments Komplete Kontrol S MK2 et MK3, série A, série M | StageRig est la DAW et chaque son une piste : les huit sons parmi lesquels se trouve celui en jeu (0–7, 8–15 et ainsi de suite) sont nommés sur son écran, celui en jeu étant sélectionné. Ses touches de piste (et ses flèches de preset) passent au son suivant ou précédent, en sautant les vides, et choisir une piste joue ce son. Dans la vue mixer, ses flèches de banque vont aux huit sons suivants ou précédents ; dans la vue plugin, elles tournent la page de boutons. Ses boutons rotatifs tournent les boutons de l'instrument, avec noms et valeurs dans la vue plugin ; dans la vue mixer, le nom et la valeur de chacun s'affichent sous les noms des sons. Sur un S MK3, la vue plugin liste aussi les plugins du son, et en choisir un là lui donne les boutons. Ses autres touches de commande peuvent être associées. | Parle le protocole DAW de Native Instruments, comme le fait ReaKontrol de REAPER. Trouvé tout seul ; un MK3 qui répond au MIDI-CI est abordé de cette façon à la place, et **MIDI simple** dans **Vos claviers** le désactive pour un clavier donné. Un MK3 a lui-même le port. Pour un MK2, un A ou un M, le port vient de Host Integration de NI : cela fonctionne donc sous Windows et macOS avec le logiciel de NI installé ; sous Linux, on peut seulement les associer. Vérifié octet par octet avec le code source de ReaKontrol (la prise de contact, chaque message dans les deux sens, les noms de port), avec des tests qui fixent chacun ; pas encore essayé sur un de ces claviers : dites-nous ce que cela donne. Une lacune connue : sous Windows et macOS, Host Integration donne à un MK1 le même port DAW, où il parle Mackie Control plutôt que ce protocole : StageRig s'adresserait donc à un MK1 dans la mauvaise langue ; sous Linux, un MK1 est au contraire piloté directement. |
| Tout clavier qui parle MIDI-CI Property Exchange (la manière standard de MIDI 2.0 de partager des noms), comme le Keystage de Korg | Son écran montre le son en jeu, et il peut choisir parmi les sons qui contiennent quelque chose. Ses boutons rotatifs portent les noms et valeurs des boutons de l'instrument ; ceux qui ne sont pas associés reçoivent l'ordre d'envoyer les contrôleurs 102 à 109, qui tournent alors les boutons. | StageRig interroge chaque clavier depuis lequel joue une entrée, une fois, quand il le trouve ; celui qui ne parle pas MIDI-CI ignore la question, et un Komplete Kontrol MK1 n'est jamais interrogé. C'est le standard, il passe donc en premier : un clavier qui y répond est abordé de cette façon même quand StageRig connaît aussi le protocole de son fabricant. Les noms des boutons utilisent les ressources propres à Korg, que lit son Keystage. Conçu d'après les spécifications publiées par la MIDI Association et celles de Korg ; pas encore essayé sur un clavier : dites-nous ce que cela donne. |
| Native Instruments Komplete Kontrol S25/S49/S61/S88 MK1 | Ses huit boutons rotatifs tournent les boutons sans association, et son guide lumineux montre les touches. Ses neuf petits écrans montrent le nom du son sur le premier et, au-dessus de chaque bouton, son nom, sa valeur et une barre montrant à quelle hauteur il est ; les noms trop longs pour huit lettres sont abrégés. Ses touches de commande peuvent être associées. | Linux seulement, et en MIDI simple tant que **MIDI simple** n'est pas décoché pour lui dans **Vos claviers**. En MIDI simple, seules ses touches, ses pédales, ses molettes et sa bande tactile sont entendues : les boutons rotatifs et les touches de commande n'atteignent jamais son port MIDI (ils ne parlent qu'au logiciel Komplete Kontrol), on ne peut donc pas les associer, et Apprendre attend en vain. Décochez **MIDI simple** et ils fonctionnent tout seuls. Établi à partir du clavier, pas d'un guide publié. Essayé sur un S88 : les lumières, les huit boutons rotatifs (tournés et touchés) et les touches de commande, ainsi que le débranchement et le rebranchement, que StageRig détecte tout seul. Les écrans ont été compris avec l'aide de la bibliothèque cabl de shaduzlabs. Branchez-le sur un port de l'ordinateur lui-même : par un hub (un hub interne compte), on l'a vu ne pas démarrer, et une coupure complète à son interrupteur le ramène. S'il cesse de répondre, StageRig le dit et les touches jouent toujours. Le paquet de StageRig vous donne le droit d'y accéder ; compilé depuis les sources, installez `Resources/70-stagerig-komplete-kontrol.rules` dans `/etc/udev/rules.d` et rebranchez-le. Les lumières supposent qu'on ne touche pas aux touches Octave et Transpose du clavier ; utilisez plutôt la transposition de StageRig. |

Les touches de tous ces claviers sont du MIDI ordinaire et jouent comme n'importe quel
clavier. Les autres claviers peuvent être associés comme ci-dessus. Les guides lumineux
des Komplete Kontrol MK2 et MK3 ne sont pas encore pilotés.

## Sorties et effets master

Tout ce qu'une entrée produit -- et chaque effet partagé -- arrive sur une
**sortie** : une paire de canaux de l'interface audio. Une nouvelle
configuration en a une, *Main*, sur les canaux 1-2, et la plupart des
installations n'ont besoin de rien d'autre. C'est dans **Options ▸ Audio et synchro ▸ Sorties et effets master...**
qu'il peut y en avoir davantage :

- **+ Ajouter** crée une sortie sur la prochaine paire libre -- *Output 2* sur
  3-4, par exemple. Si l'interface n'a pas encore ouvert ces canaux, ouvrez
  **Audio...** et cochez-les ; la liste **Canaux de l'interface** ne propose
  que des canaux ouverts. **Nom** renomme la sortie ; **- Retirer** l'enlève et
  déplace ses entrées vers la première. La dernière sortie ne peut pas être
  retirée.
- Chaque entrée a un sélecteur **Sortie** sous la liste des entrées. Mettez le
  clavier du bas sur sa propre sortie, et la console le reçoit sur ses propres
  canaux ; mettez une piste de clic sur la paire des in-ears.
- Chaque instrument d'un son peut lui aussi avoir sa propre sortie : **VERS LA SORTIE**
  sur sa ligne (affiché dès qu'il existe une deuxième sortie). Superposez un
  piano et un orgue sur un même clavier, envoyez le piano sur 1-2 et l'orgue
  sur 3-4, et l'ingé son de façade les équilibre séparément, sans deuxième
  entrée clavier à configurer. Un instrument sur sa propre sortie ne passe pas
  par les effets du son ni par les effets d'entrée du clavier (ses propres
  effets, et les effets partagés, s'appliquent toujours) ; mettez l'effet dont il a
  besoin sur l'instrument lui-même. Un son prêt venu d'ailleurs joue tous ses
  instruments sur la sortie de son clavier.
- Chaque sortie a un **Volume master** et des **EFFETS MASTER**, appliqués à
  tout ce qui y arrive : un limiteur ou un égaliseur avant la console. Ces
  effets ne font partie d'aucun son : un changement de programme ne les
  relance donc jamais.
- Une pédale ou un bouton peut régler ce volume -- un fader master sans toucher
  à un plugin : appuyez sur **Apprendre...** à côté du volume, ou faites un clic droit sur le
  fader de la sortie dans la console, et bougez-le. Cela marche sur n'importe quel clavier et
  canal, et toute valeur compte (un fader n'est pas un appui). La courbe est
  celle d'un fader : à mi-course, on est 12 dB sous le maximum. Le maximum est
  0 dB, sauf si vous choisissez plus : une fois la pédale apprise, la case à
  côté d'elle (**Pédale levée : 0 dB**) monte jusqu'à +12 dB, pour une salle
  trop calme ou une interface qui a besoin d'un coup de pouce. La pédale prend
  la main sur le volume comme le dit le réglage **Bouton décalé de la valeur**
  de l'installation (Rattrapage, sauf si vous le changez) : si vous avez bougé
  le volume à l'écran, elle attend donc d'arriver à cette valeur.

Le sélecteur **GUI** de la tablette liste les effets master d'une sortie sous
chaque entrée qui y arrive, avec les effets de l'entrée elle-même et les effets
partagés que son son utilise.

### Mix de retour : à chacun son propre mix dans les in-ears

Une sortie peut être un **mix de retour** : en plus de tout ce qu'on lui
envoie, elle entend toutes les entrées, la piste d'accompagnement et chaque effet
partagé, chacun à un niveau propre à ce mix. La première sortie reste le mix
principal et ne change pas : on peut donc se monter dans ses oreilles sans que le
public le sache.

1. Ajoutez une sortie sur les canaux où sont branchés les in-ears (ou un retour
   de scène).
2. Sélectionnez-la et cochez **Un mix de retour (in-ears) : il entend toutes les entrées**.
   Elle démarre comme une copie du mix principal : tout à 0 dB, et chaque effet
   partagé au niveau qu'il y a.
3. **Ouvrir ce mix** ouvre ses niveaux : une barre pour chaque entrée, une pour la
   **Piste d'accompagnement** (avec les éventuels instruments partagés) et une
   pour chaque effet partagé, à son nom. Tout en bas, c'est coupé ; un double-clic
   remet à 0 dB. Le **Volume master** de la sortie règle le volume du mix
   entier.

Les niveaux sont enregistrés avec la configuration. Chaque mix demande sa
propre paire de canaux : une interface à quatre sorties donne donc le mix principal
et un mix de retour, une interface à huit en donne trois. Un instrument ou un
fichier d'accompagnement envoyé directement à la sortie de retour (un clic que
seule la batterie entend) y joue toujours comme avant. Sur la tablette, chaque
personne choisit le mix qui est le sien et règle ces niveaux depuis le pupitre :
voir [L'onglet Mixage](#longlet-mixage).

### Plus de sorties qu'une seule interface n'en a

StageRig joue par une seule interface audio, celle choisie dans **Audio...**,
et chaque sortie est une paire de ses canaux (ou un seul canal, en mono) :
jusqu'aux 64 premiers. S'il vous faut plus de sorties, prenez **une seule interface avec assez de sorties**
-- une interface à 8 sorties donne quatre paires stéréo, et une console
numérique qui fait office d'interface USB en donne souvent 16 ou plus.

Le système audio de Linux peut réunir deux interfaces en un seul appareil, et
StageRig verrait tous leurs canaux. Pour un concert, nous le déconseillons :

- **Deux interfaces, ce sont deux horloges**, et ces horloges dérivent l'une
  par rapport à l'autre. Le système audio les garde ensemble en
  rééchantillonnant l'une d'elles en permanence, ce qui ajoute du retard sur
  cette interface et prend du temps de processeur dont les plugins auraient
  l'usage.
- **Deux fois plus de choses peuvent lâcher.** Un blocage USB ou un câble mal
  branché sur l'une des deux interfaces peut faire tomber l'appareil réuni, et
  toutes les sorties avec lui, pas seulement celles de cette interface.
- **StageRig n'est pas testé de cette façon** : un problème sur scène serait
  donc un problème que personne n'a encore jamais vu.

Si vous avez déjà deux interfaces qui partagent une horloge -- l'une réglée
pour suivre l'autre par un câble word clock ou S/PDIF -- la dérive disparaît,
mais les deux autres raisons demeurent.

### La table de mixage

*En vidéo :* [Mix the Whole Band](https://youtu.be/utrDvdshOQQ) fait le tour de la table de mixage en moins de trois minutes, et
[Guitar and Vocals](https://youtu.be/382Ot36g-9M) montre une partie qui entre en fondu.

**Mixage**, dans la barre d'outils, met la table de mixage en bas de la fenêtre
principale, comme **Clavier** le fait pour le clavier. **Plein écran**, en haut
à droite, lui donne toute la fenêtre, avec les morceaux à côté ; **Options ▸
Audio et synchro ▸ Mixage...** l'ouvre dans sa propre fenêtre. C'est toute
votre installation côte à côte, chaque niveau avec son vumètre.

**De quel mix il s'agit**, c'est la rangée du haut qui le dit. Les faders sont
un mix à la fois, et la ligne à côté des onglets indique lequel, et s'il vaut
pour tous les sons et morceaux :

- **Main**, c'est ce que le public entend : votre première sortie, avec le nom
  qu'elle a sous **Sorties**. La table s'ouvre dessus ;
- ensuite, un onglet pour chaque mix de retour, à son nom : les faders deviennent
  ce que cette personne entend ;
- **+ Ajouter** met quelque chose de nouveau sur la table : une **entrée** (un
  clavier, un micro ou un instrument), un **groupe**, un **effet partagé**, dont
  vous choisissez le plugin, ou un **mix de retour** sur deux sorties libres de
  l'interface.

Dans une fenêtre étroite, les onglets deviennent un seul bouton avec un menu.

**Qu'est-ce que c'est ?** Pointez n'importe quel élément de la table de mixage :
la ligne du bas dit en une phrase à quoi il sert.

**Le mix principal** se lit de gauche à droite, comme le son le traverse :

- **Entrées**, les mêmes que dans votre liste ENTRÉES. Une tranche appartient à
  l'entrée, pas au son : elle reste donc où vous l'avez mise quand les sons et
  les morceaux changent ;
- **Groupes**, les groupes que vous avez créés (voir plus bas) ;
- **Clic**, le niveau du clic et du décompte ;
- **Effets partagés**, par exemple une seule réverb que toutes les entrées
  peuvent utiliser. **Utilisé par :** nomme les entrées qui s'en servent en ce
  moment, par leur propre bouton ou par le son qu'elles jouent ; dessous, l'effet
  lui-même ; **Par entrée...** montre côte à côte ce que chaque entrée en
  reçoit ; puis le fader, le niveau de l'effet ; et tout en bas **Vers Main**, la
  sortie où il joue, à presser pour en choisir une autre. Le fader est son niveau
  à cet endroit et nulle part ailleurs : chaque mix de retour entend l'effet
  aussi, à un niveau propre. Un effet partagé encore sans plugin n'a que
  **Choisir un effet** et **Retirer...**, et aucune entrée ne le propose. Chacun a
  sa couleur, la même sur chacun de ses boutons, et pointer un bouton allume sa
  tranche ;
- **Sorties**, le volume de chaque sortie, avec ses effets master. Sous son nom
  se trouvent son rôle et les canaux de l'interface sur lesquels elle joue :
  **Mix principal**, la première, est ce que le public entend ; un **Mix de
  retour** entend toutes les entrées à ses propres niveaux ; une **Sortie en
  plus** ne joue que ce qu'on lui envoie. En ambre, une autre sortie joue sur les
  mêmes canaux et on entend les deux ensemble. Le bouton du bas est **Ouvrir ce
  mix** sur un mix de retour, qui mène à son onglet, ou **Réglages**
  pour les canaux de la sortie, sa pédale de volume, et pour en faire un mix de
  retour.

**La tranche d'une entrée**, de haut en bas :

- **le son qu'elle joue.** Appuyez dessus pour avoir les instruments de ce son à
  côté de l'entrée, chacun avec un fader, un interrupteur **Marche** et **Ouvrir**
  (et, pour une entrée audio, son **Niveau d'entrée**). Appuyez encore pour les
  ranger. Eux changent avec le son ;
- **EFFETS D'ENTRÉE** (*tous les sons*) et **EFFETS DU SON** (*ce son*). Ceux de
  l'entrée restent quel que soit son son ; ceux du son appartiennent au son joué
  en ce moment et changent avec lui. (Un clavier traverse d'abord les effets de
  son son, puis les siens ; un micro ou une guitare, d'abord les siens.) Quand
  les instruments du son sont affichés, l'instrument unique d'un son a la même
  liste ; s'il y en a plusieurs, chacun montre ses **EFFETS DE L'INSTRUMENT**
  (*lui seul*), qui sont aussi en haut de ceux du son. Cliquez sur un nom pour
  ouvrir l'effet, et sur son voyant pour le contourner. **+ Effet** ajoute un de
  vos plugins. Un clic droit donne l'ordre, la suppression, et tous les effets
  dans une seule fenêtre, où une pédale peut apprendre à en commuter un ;
- **EFFETS PARTAGÉS**, un bouton rotatif pour chacun : la quantité que cette
  entrée en reçoit. L'effet lui-même est sur sa propre tranche (voir plus bas) ;
- **Groupes**, les groupes dont elle fait partie, dès qu'il y en a ;
- **Pan**, sa place de gauche à droite. Double-cliquez pour le centre ;
- **le fader**, le niveau de l'entrée dans le mix principal. Ses effets partagés
  le suivent : si vous baissez une voix, sa réverbération baisse aussi. Les mix de
  retour ne le suivent pas : baisser la guitare en façade la laisse là où la
  batterie l'avait mise dans ses oreilles ;
- **Muet**, pour le mix principal aussi : il coupe l'entrée en façade, et ses
  effets partagés avec elle. Les mix de retour la gardent : une voix coupée entre
  les morceaux s'entend donc toujours elle-même ;
- **Solo** (voir plus bas).

Une table de mixage basse n'a pas la place pour tout cela, et met les effets et
les effets partagés derrière un bouton chacun : appuyez sur **Plein écran** pour
les avoir sur les tranches.

**Un effet à soi, ou un effet partagé ?** Un effet sur l'entrée est pour elle
seule, et tout son signal y passe : un EQ, un compresseur, un gate. Un effet
partagé sert à tout le groupe, une réverbération ou un delay : chaque entrée en
prend ce qu'elle veut, il y en a un seul à régler au lieu de huit, et le groupe
sonne comme s'il était dans une même pièce.

**Les effets partagés d'une entrée.** Chaque entrée a un bouton rotatif pour
chaque [effet partagé](#effets-partagés--une-réverb-pour-tous-les-sons), avec le
nom de l'effet et sa quantité. Faites-le glisser vers le haut ou le bas ;
double-cliquez pour couper. Il appartient à l'entrée : une voix garde donc sa
réverbération quel que soit son son, et ce qu'un son utilise sous ses propres
**EFFETS PARTAGÉS** s'y ajoute. Il suit le fader, si bien que la réverbération
baisse avec la voix, et il suit le panoramique. Faites un clic droit dessus et
choisissez **Fixe** : l'effet reste alors tel quel quand le fader bouge, au
centre, et le bouton indique *(fixe)*. **Muet** coupe les deux. Tant qu'aucun
effet partagé n'existe, **+ Effet partagé** demande quel effet vous voulez, crée
le premier et en met un peu sur cette entrée. Un effet partagé sans plugin n'a
pas de bouton ici et ne s'entend pas ; c'est sur sa tranche, sous **Effets
partagés**, qu'on lui en donne un. Éteindre l'effet avec son voyant le coupe, et
il ne reste que le son propre des entrées.

Pour régler un effet pour tout le groupe, appuyez sur **Par entrée...** sur sa
tranche. Le premier fader est le niveau de l'effet, les autres sont ce que chaque
entrée en reçoit. Le bouton sous chacun indique **Suit** tant que l'effet baisse
avec le fader de cette entrée ; cliquez dessus pour **Fixe**. **Retour à Main**
ramène au mix. Les quantités sont les mêmes dans tous les morceaux.

**Les mix de retour sur les faders.** Chaque sortie qui est un mix de retour (voir
[Mix de retour](#mix-de-retour--à-chacun-son-propre-mix-dans-les-in-ears)) a son
onglet. Appuyez sur celui de la batterie et les faders deviennent les oreilles de
la batterie : d'abord le niveau du mix lui-même, puis un fader pour chaque
entrée, la piste d'accompagnement, chaque effet partagé et le **Clic** tels
qu'on les y entend. Rien de ce qu'on bouge dans cette vue ne change le mix
principal. Au début, le clic est coupé dans chaque mix : montez-le pour qui le
veut, aussi fort que cette personne le veut. (La sortie sur laquelle un morceau
joue déjà son clic continue de le recevoir au niveau du fader **Clic**.) Chaque
fader est le niveau de l'entrée dans ces oreilles par rapport à ce qu'elle donne
après ses propres effets et avant son fader du mix principal : 0 dB, c'est comme
elle arrive. Le vumètre à côté montre ce qui parvient au mix. Un mix de retour
est le même dans tous les morceaux.

**Entendre le mix principal**, sous le niveau du mix de retour, met le mix
principal dans ces oreilles : tant que c'est actif, elles jouent exactement ce
qui sort de la première sortie, effets master compris, à leur propre volume, et
non leur mix. Cela sert à vérifier le son de façade depuis la scène ; ce n'est
jamais enregistré, et l'éteindre ramène le mix. Une tablette qui a son propre mix
de retour a le même interrupteur en haut de **Mon mix**.

**Solo.** **Solo** sur une entrée vous permet de l'entendre seule, et plusieurs
entrées peuvent être en solo à la fois. L'endroit où vous l'entendez se choisit
sous **Plus...**, en bas à droite, dans **Solo vers**. Laissé sur le mix
principal, toutes les autres entrées s'y taisent aussi longtemps que le solo est
actif ; c'est fait pour une balance, pas pour un concert. (La piste
d'accompagnement et les mix de retour continuent.) Dirigé plutôt vers une sortie
-- que vous avez créée pour votre casque --, le solo fait jouer à cette sortie
les entrées en solo seules, telles qu'elles sonnent avant leurs faders, et le mix
principal ne change pas du tout ; quand rien n'est en solo, elle revient à ce
qu'elle joue d'habitude, et **Solo vers :**, en bas, dit de quelle sortie il
s'agit. **Annuler les solos** apparaît tant que quelque chose est en solo. Les
solos ne sont jamais enregistrés : une configuration ne peut donc pas s'ouvrir
avec la moitié du groupe muette.

**Groupes.** **+ Ajouter**, à côté des onglets, puis **Groupe** crée un fader et
un **Muet** pour plusieurs entrées : les voix, la batterie, tout le monde sauf le
chant pendant qu'on parle entre les morceaux. Il demande aussitôt un nom et les
entrées qui en font partie. Sa tranche en donne la liste, et **Entrées...** y
permet d'en changer ; **Groupes** sur chaque entrée aussi. Une entrée peut être
dans plusieurs groupes. Le fader d'un groupe s'ajoute à ceux des entrées, et son
muet les coupe toutes à la fois, dans le mix principal. Faites un clic droit sur
le nom d'un groupe pour le supprimer. Il y a de la place pour huit.

**Le mix propre à un morceau.** Les faders et les muets du mix principal sont les
mêmes pour tout le concert, jusqu'à ce qu'un morceau ait besoin des siens :
quelqu'un d'autre prend le chant principal, le titre acoustique demande une
batterie plus basse. Choisissez le morceau, cochez **Mix propre à ce morceau**
à côté des onglets, et réglez les entrées et les groupes pour lui. La ligne y dit
alors que les faders ne valent que pour ce morceau. Dès lors, la table de mixage
s'y place chaque fois que ce morceau est choisi, et revient au mix du concert au
prochain morceau qui n'en a pas. Ce que vous bougez pendant que le morceau est
en place est gardé pour ce morceau seul ; décochez la case, et le morceau joue
de nouveau sur le mix du concert. Les panoramiques, les mix de retour et le niveau
du clic restent les mêmes pour tous les morceaux. Un morceau partagé comme
fichier laisse son mix derrière lui, puisque ce mix désigne les entrées de cette
configuration.

**Plus...**, en bas à droite, contient ce dont on n'a besoin que de temps en
temps : **Solo vers**, **Chercher le larsen** et **Enregistrer aussi chaque
entrée**. Ce qui est actif s'affiche à côté, pour le voir et l'éteindre.

**Chercher le larsen**, sous **Plus...**, écoute tous les micros et toutes les entrées
audio à la recherche d'un sifflement : une note fixe et étroite qui se détache
nettement de tout ce qui l'entoure, ce qu'est un larsen quand il démarre. Quand
il en entend un, un bouton rouge dit où -- *Vocals siffle à 2.51 kHz : couper*
-- et si vous appuyez dessus, il place une coupure étroite de 12 dB à cette
fréquence sur cette entrée, avant ses effets : le mix principal et tous les mix de
retour en sont donc débarrassés. Si ça siffle encore au même endroit, un nouvel appui
creuse la même coupure de 6 dB de plus. Pour chasser les larsens d'une salle
avant le concert, activez-le et montez les micros lentement, en coupant chaque
sifflement à mesure qu'il est signalé. **coupures...** liste les coupures
faites, chacune pouvant être retirée ; une entrée en garde six au maximum, et
elles sont enregistrées avec la configuration. Une note tenue à la flûte, au
sifflet ou sur un synthé très pur peut ressembler à un larsen : rien n'est coupé
tant que vous n'avez pas appuyé sur le bouton.

**Enregistrer aussi chaque entrée**, sous **Plus...**, fait d'un enregistrement un
multipiste : voir [Enregistrer le concert](#enregistrer-le-concert).

Les faders des instruments sont les mêmes niveaux que partout ailleurs, il n'y a
donc rien de nouveau à apprendre : bougez un fader, et le **Niveau** de
l'instrument bouge avec lui ; et tant qu'un morceau avec des parties est en
place, le changement vaut pour la partie, comme dans la fenêtre principale. La
fenêtre vous suit quand vous changez de son. Double-cliquez sur un fader pour
0 dB, ou tapez un nombre en dessous. Un vumètre est vert, orange à partir de
-9 dB et rouge dans le dernier décibel, avec des repères à -6, -12, -24 et
-48 dB. Un trait garde pendant une seconde et demie le niveau le plus fort
atteint, et le petit voyant au-dessus s'allume quand on touche le maximum et
reste allumé jusqu'à ce que vous cliquiez dessus : une entrée qui a saturé pendant
que vous regardiez ailleurs se voit donc encore. Le vumètre d'un groupe est
celui de son entrée la plus forte.

## Morceaux et set lists

*En vidéo :* [Songs Deep Dive](https://youtu.be/vR5yD0FFda8) montre ce
chapitre et ceux qui le suivent -- parties, partitions, pistes d'accompagnement
et set lists -- en situation de jeu.

Un **morceau**, c'est l'instant où le groupe commence à jouer : un son sur
chaque clavier, au bon tempo. Une **set list**, c'est l'ordre dans lequel les
morceaux arrivent. Sans cela, lancer un titre veut dire choisir Upper 002, puis
Lower 001, puis le tempo -- trois gestes, au mauvais moment.

Le panneau des morceaux est tout à gauche : tous les morceaux en haut sous
**MORCEAUX**, l'ordre de passage de la set list choisie en dessous sous
**SET LIST**. **Morceaux**, dans la barre d'outils, le masque et l'affiche.

La ligne de chaque morceau montre son nom, puis son tempo, un son par clavier
(*002 Rhodes   001 Bass*), *♪ partition* quand il en a une, ou *(aucun son
enregistré : appuyez sur Capturer)*. Pendant que la piste d'accompagnement d'un
morceau est lue en mémoire, la ligne à côté de **Lecture** indique
*chargement*.

### Créer un morceau

Commencez par tout mettre en place : choisissez le son de chaque clavier, réglez
le tempo. Puis appuyez sur **+ Nouveau morceau**. La fenêtre montre exactement ce qui va être
gardé et demande un nom.

Toute l'idée est là : un morceau se souvient de ce qui était chargé quand vous
l'avez capturé, au lieu d'être rempli à la main. Pour changer les sons qu'un
morceau utilise : sélectionnez le morceau, mettez chaque clavier sur le son
voulu, appuyez sur **Capturer**. Il garde ce que chaque clavier joue en ce
moment, plus le tempo et la transposition (un morceau dont la transposition
déplace la partition garde la sienne), et la ligne d'état dit ce qui a été
gardé. Quand le morceau en cours a des parties, le bouton indique **Capturer la
partie** et enregistre dans la partie en cours, puisque ce sont les parties que
le morceau joue. Quand le morceau sélectionné n'est pas celui qui joue, il
demande d'abord.

Un morceau contient un **numéro de programme par entrée**, pas une copie des
plugins. Modifier le son 002 change donc tous les morceaux qui l'utilisent : un
seul endroit pour corriger un son. Une entrée que le morceau ne nomme pas est
laissée tranquille, ce qui est bien ce que vous voulez pour un clavier dont vous
ne vous servez pas dans ce titre. **Modifier...** règle cela clavier par
clavier : choisissez **Ne pas y toucher : garder le son en place**, et Capturer
le respecte.

- **Modifier...** ouvre le morceau : **Nom**, **Notes de scène**, **Tempo**,
  **Transposer**, **Écrit en** et **Gamme**, **La transposition déplace**, et **Enregistrer**.
- Les **Notes de scène** sont un texte libre affiché sous le morceau sur la
  tablette pendant qu'il se joue -- la tonalité, un décompte, « attention aux
  riffs de cuivres » : tout ce que vous écririez sur une set list en papier.
- Un **Tempo** vide veut dire « ne pas toucher au tempo », ce qui n'est pas la
  même chose que zéro. Servez-vous-en pour un morceau dont le tempo est celui que
  vous avez tapé en dernier.
- **Écrit en** et **Gamme** donnent la tonalité du morceau telle qu'il est écrit
  -- ré majeur, la mineur naturel : la tonalité de sa grille d'accords et des
  parties que vous avez créées. Sélectionner le morceau met tous les effets
  **Gamme** et **Trait** qui suivent la tonalité du morceau (tous la suivent, à
  moins que vous n'en choisissiez une sur la ligne) dans la tonalité qui sonne.
  Une grille d'accords qui indique sa tonalité (`{key: G}`) s'affiche dans la
  tonalité du morceau. *Aucune* laisse chaque effet dans sa propre tonalité et
  chaque partition comme écrite.
- **Transposer** indique à quelle distance de la tonalité écrite le morceau se
  joue ce soir -- un ton plus bas pour la voix : écrit en C, joué en A#, -2.
  Sélectionner le morceau l'applique. **La transposition déplace** dit ce
  qu'elle déplace :
  - **Les claviers** (comme tous les morceaux le faisaient avant) : la partition
    reste comme écrite, vous jouez les positions que vous connaissez, et les
    claviers sonnent plus bas.
  - **La partition** : elle s'affiche dans la tonalité jouée, A#, et les claviers
    jouent tels quels -- pour qui lit la partition plutôt que de suivre ses
    mains. Il faut pour cela une tonalité écrite et une grille d'accords avec une
    ligne `{key:}` ; un morceau sans elles déplace toujours les claviers, par
    demi-tons.

  Dans les deux cas, les effets Gamme et Trait jouent en A#, et une piste
  d'accompagnement réglée sur **Transposer aussi les fichiers** se déplace selon
  la transposition.
- **Tonalité...**, à côté de **Partition...**, fait la même chose dans une petite
  fenêtre, pour le morceau sélectionné : la tonalité écrite, celle à choisir sous
  **jouer en** (ou **-** et **+**, un demi-ton à la fois ; **Revenir à l'original**
  l'efface), et ce que le décalage déplace. Chaque changement prend effet
  aussitôt : c'est donc le moyen rapide de déplacer un morceau en concert. Son
  bouton affiche la tonalité : *Tonalité : A# (C -2)*.
- Sur la tablette, la tonalité s'affiche sous le morceau en cours ;
  **touchez-la** pour faire les mêmes choix depuis le pupitre -- la tonalité et
  la gamme écrites, la tonalité où jouer, **-** et **+**, **Revenir à l'original**,
  et **Les claviers** ou **La partition** quand le morceau a une partition qui
  peut se déplacer. Les effets et la partition suivent aussitôt, et l'ordinateur
  portable aussi.

  *En vidéo :* [Play a Song in Another Key Tonight](https://youtu.be/_MVvn1iuYhE) passe un
  morceau en mi bémol depuis la tablette, déplace plutôt la partition, et emmène
  les pistes d'accompagnement avec lui.

- **Trouver un morceau**, au-dessus de la liste, la réduit à mesure que vous
  tapez -- par nom, par notes de scène, ou par ce qu'il charge (« kontakt »,
  « 002 ») -- pour une liste devenue trop longue à faire défiler. Échap l'efface ;
  la sélection suit le morceau.
- **Supprimer...** supprime le morceau sélectionné, après avoir dit de combien de
  set lists il sera retiré. C'est irréversible.
- **Clic droit sur un morceau**, dans l'une ou l'autre liste, pour un menu qui ne
  le joue pas : **Modifier...**, **Dupliquer le morceau**, le mettre au début ou à
  la fin de la set list, l'en retirer, et **Supprimer le morceau...**. Les flèches
  du clavier choisissent aussi un morceau sans le jouer ; **Entrée** le joue.
- **▲ ▼**, à côté de la liste des morceaux, la réordonnent. Les set lists
  continuent de jouer dans leur propre ordre : elles suivent le morceau, pas sa
  position.
- **Partition...** est la partition du morceau : en ouvrir une, **Nouvelle grille d'accords...**,
  **Joindre un fichier...** et **Retirer** (voir *Les partitions sur le pupitre*).
  **Parties et piste d'accompagnement...** ouvre la fenêtre du morceau : ses
  parties -- couplet, refrain, solo -- et ce que joue chaque clavier dans
  chacune (voir *Les parties*), et en dessous sa piste d'accompagnement, s'il en
  a une : les fichiers audio et MIDI, avec les parties sur une ligne de temps
  (voir *Pistes d'accompagnement*).

### Créer une set list

**Set list...** est le menu des set lists : celles que vous avez sont listées
sous **Set lists** -- cliquez sur l'une d'elles pour en faire la set list
active --, puis **Nouvelle set list...**, **Renommer cette set list...**,
**Dupliquer cette set list**, **Monter cette set list**, **Descendre cette set
list** et **Supprimer cette set list...** (qui demande d'abord ; les morceaux
eux-mêmes sont gardés).

**Faites glisser un morceau** de **MORCEAUX** à sa place dans la set list, ou une
ligne de la set list à une autre place : un trait montre où elle arrivera. Ou
bien, un morceau étant sélectionné, **Ajouter à la set list** le met à la fin,
**▲ ▼**, à côté de la set list, la mettent dans l'ordre, et **Retirer** l'enlève
de la set list sans supprimer le morceau.

Les set lists peuvent aussi être créées, ordonnées, copiées et supprimées depuis
la tablette : **Modifier**, à côté de son champ de recherche (voir *Set list*
dans *La tablette*).

Un morceau peut figurer dans plusieurs set lists, et plusieurs fois dans la même
-- les rappels, ça arrive.

### Jouer une set list

Cliquez sur un morceau pour le charger : toutes les entrées qu'il nomme, et son
tempo, d'un seul coup. Un clic dans **SET LIST** déplace aussi la position à
partir de laquelle avancent les pédales ; un clic dans **MORCEAUX** charge le
morceau sans la déplacer. Pendant qu'un morceau hors de la set list joue, celui
où mène **Morceau suivant** est marqué **SUIVANT**. Retirer de la set list le
morceau que vous jouez ne vous fait pas perdre votre place non plus : **Morceau
suivant** continue de là où il était.

Un clic sur le morceau qui joue déjà, sa piste d'accompagnement en marche, ne
fait rien, pour qu'un clic malheureux ne le reprenne pas au début : appuyez
d'abord sur **Arrêter**. **Morceau précédent** et **Morceau suivant**, au-dessus
de la set list, la parcourent.

Charger un morceau, c'est envoyer un changement de programme à toutes les
entrées qu'il nomme : **Traîne** et les notes tenues s'appliquent donc comme
quand vous changez de son à la main, et rien n'est coupé au milieu d'une note.
Changer le son d'un clavier ne change pas le morceau.

Deux pédales font la même chose. **Pédales...** les apprend :
sur les lignes **Morceau suivant** et **Morceau précédent**, appuyez sur
**Apprendre...**, puis sur la pédale, plutôt que de chercher ce qu'elle envoie,
et sur **OK** (**Oublier** en désapprend une). Elles
fonctionnent quoi qu'il y ait de chargé et quelle que soit l'entrée par laquelle
elles arrivent, et elles disent où vous en êtes (« 2/8 Green Onions ») dans la
barre d'état, car une pédale ne donne par elle-même aucune confirmation. On
s'arrête à la fin au lieu de revenir au premier titre. La même liste apprend des
pédales pour **Partie suivante / fin de vamp**, **Lancer / arrêter la piste** et
**Taper le tempo**. La pédale de partie suivante est celle dont on ne se passe
plus : elle avance dans les parties du morceau -- avec une piste
d'accompagnement, en arrivant comme le morceau le règle (fin de la partie,
mesure suivante ou temps suivant) -- et libère une vamp.

Sur la tablette, l'onglet Set list est la même chose depuis le pupitre -- voir
*La tablette*.

### Donner un morceau à une autre personne

**Partager...**, à côté du champ de recherche dans le panneau des morceaux,
propose **Enregistrer « ... » comme fichier à envoyer...**, qui garde le morceau
sélectionné dans un seul fichier : les sons que joue chaque clavier, les
parties, le tempo, la tonalité et les notes du morceau, et toutes ses
partitions. Ajoutez-y un mot si vous le voulez, et dites quel clavier porte le
morceau. La fenêtre liste ce qui part, et dit ce qui ne le peut pas : les
enregistrements de la piste d'accompagnement, les effets partagés de la
configuration, les sons d'une entrée audio, et les messages à vos propres
appareils MIDI.

**Partager... ▸ Ouvrir un fichier de morceau...** en ouvre un, ou déposez le
fichier sur le panneau des morceaux. Il nomme les plugins qui manquent ici, et
demande lequel de vos claviers joue quelle partie. Rien de ce que vous avez
n'est remplacé : les sons vont dans des places vides, les partitions à côté des
vôtres, et le morceau à la fin de la liste. Mettez-le dans une set list comme
n'importe quel autre.

**Quand vous avez moins de claviers que le morceau.** Mettez deux parties sur un
seul clavier et choisissez comment les jouer :

- **Partager le clavier** -- les deux à la fois, une partie sous chaque main.
  Choisissez laquelle va à gauche et où commence le côté droit. Un côté qui
  tombe hors de portée peut être déplacé par octaves, et la pédale de sustain
  peut tenir les deux côtés ou un seul.
- **Jouer une partie** -- l'autre est laissée de côté.
- **Alterner** -- chaque partie du morceau devient deux, une par son.
  **Partie suivante**, sur un bouton ou une pédale, passe de l'une à l'autre.

**Par la bibliothèque communautaire.** **Partager... ▸ Trouver des morceaux dans la bibliothèque communautaire...**
liste les morceaux que d'autres musiciens ont partagés, avec le tempo, la
tonalité, les parties et les partitions de chacun ; **Ajouter à mes morceaux...**
en ouvre un exactement comme s'ouvre un fichier de morceau.
**Partager... ▸ Partager « ... » dans la bibliothèque communautaire...** y met le
morceau sélectionné à la disposition de tous. Dites de qui il est et de quel
genre de morceau il s'agit, et choisissez si ses partitions partent aussi. Le
partage demande la même connexion que pour partager un son, et vous pouvez
retirer le morceau ensuite. Les morceaux sont aussi sur le site, à
[stagerig.org](https://stagerig.org/library.html#songs), où tout le monde peut
les parcourir et les télécharger.

Ensuite, c'est du StageRig ordinaire : changez le partage du clavier, les
niveaux ou les parties comme dans un morceau à vous. Que la pédale tienne ou non
un instrument se règle dans le menu des canaux qu'il écoute (**Tenues par la pédale de sustain**).

### Les parties : les étapes d'un morceau

Un morceau garde rarement le même son du début à la fin : le couplet veut le
piano seul, le refrain la nappe en dessous, le solo un lead par-dessus. Dans
StageRig, un morceau a des **parties**, et le morceau en cours les parcourt dans
l'ordre, depuis **Partie suivante** sur le panneau des morceaux, une pédale
(**Contrôles ▸ Partie suivante / fin de vamp**), les boutons numérotés sous les
commandes de lecture du panneau, les boutons du clavier lui-même ou la tablette.
Dans un morceau joué à la main, chaque changement arrive à l'instant où vous le
demandez ; dans un morceau avec piste d'accompagnement, il arrive là où le
morceau le dit -- à la fin de la partie, à la mesure suivante ou au temps suivant
(voir *Quand un changement de partie prend effet*). Dans les deux cas, les touches que
vous tenez continuent de sonner.

**Parties et piste d'accompagnement...**, sous la liste des morceaux, les ouvre,
en haut de la fenêtre du morceau. Un morceau se construit depuis les touches :
préparez chaque clavier pour la première partie, appuyez sur
**+ Ajouter une partie** ; préparez-les pour la partie suivante, ajoutez-en une
autre. Une partie contient, pour chaque clavier, son son, chacun des instruments
de ce son allumé ou éteint et à son niveau, et chacun de ses effets actif ou
contourné : un seul son peut donc porter tout le morceau. Mettez-y le piano, la
nappe et les cordes, éteignez la nappe et ajoutez le couplet, allumez-la,
baissez le piano et ajoutez le refrain. Un morceau en dix parties demande un son,
pas dix. Il en va de même pour un son que vous utilisez dans beaucoup de
morceaux : un seul son de B3 avec un simulateur d'ampli dessus, l'ampli contourné
dans les morceaux qui le veulent propre, actif dans ceux qui le veulent saturé,
et c'est la partie qui décide. Dans la fenêtre, chaque partie a **Aller** (y
aller maintenant), **Capturer** (en faire ce qui joue en ce moment, en gardant ses
autres actions ; le bouton indique ensuite **Annuler**, qui remet ce que la
partie contenait), **Actions...** (une partie de la piste d'accompagnement coupée,
un ordre envoyé à une console lumière ou à un synthé matériel, ou n'importe quel
instrument ou effet à la main) et **▲** pour la monter (une partie d'une piste
d'accompagnement a son temps et une case **Vamp** à la place) ; cliquez sur un
nom pour la renommer. Entrer dans le morceau, c'est entrer dans sa première
partie, et la partie en cours est allumée.

**Une touche, un pad ou une pédale pour chaque partie.** Quand vous décidez sur le
moment de ce qui vient ensuite, avancer dans l'ordre n'aide pas. Cliquez sur
**Apprendre...** à côté d'une partie, appuyez sur ce qui doit vous y mener, puis sur **OK** : un
pad, un bouton, une pédale -- ou, sur un clavier qui n'a rien de libre, une touche
que vous ne jouez pas dans ce morceau, les plus graves par exemple. À partir de
là, elle va directement à cette partie, depuis n'importe quelle autre. Elle ne
fait cela que tant que le morceau est en place : une touche donnée à une partie
ne produit aucun son, et un clavier à touches lumineuses l'affiche en orange, le
plus vif pour la partie en cours. Dans tous les autres morceaux, elle redevient
elle-même. Les boutons de programme d'un clavier peuvent s'apprendre aussi, quel
que soit le réglage **Changement de programme**. Le bouton montre ce qui a été
appris ; cliquez dessus pour en apprendre un autre ou l'oublier. Et sans la
moindre touche libre, la tablette a un bouton pour chaque partie, par son nom.

**Les fondus.** Une partie met normalement chaque instrument à sa place d'un seul
coup. Choisissez une durée dans la case **Sans fondu** de la partie (1, 2, 4, 8
ou 16 secondes), et les instruments y glissent quand on entre dans la partie :
celui qu'elle allume entre en fondu, celui qu'elle éteint disparaît en fondu, les
notes que vous teniez sonnant encore, et un niveau qui change bouge en douceur.
Une nappe qui enfle sous le dernier refrain, ou des cordes qui s'éteignent
pendant l'outro, c'est une partie avec un fondu. Ce sont les niveaux des
instruments qui fondent ; les effets et les sons, eux, changent toujours d'un
coup.

Ce qu'une partie fait à un instrument ou à un effet ne vaut que pour elle : le
son tel qu'enregistré n'est jamais modifié parce qu'on le joue, et choisir le
son par un autre moyen -- dans la liste, par une pédale, par les boutons du
clavier -- le joue comme enregistré. Les lignes d'instruments, les lignes
d'effets, le panneau Scène et la tablette montrent ce qui joue maintenant.
Allumer ou éteindre un instrument ou un effet, ou changer un niveau, pendant
qu'un morceau avec des parties est en place vaut aussi pour cette partie : la
barre d'état le dit, le son tel qu'enregistré (et tous les autres morceaux qui
l'utilisent) ne change pas, et la partie le garde une fois que vous appuyez sur
son **Capturer**, ou sur **+ Ajouter une partie** dans un morceau joué à la main
(sur une piste d'accompagnement, **+ Ajouter une partie** marque une nouvelle
partie là où en est la piste, qui ne contient rien tant qu'on n'a pas appuyé sur
son **Capturer**). Quand aucun morceau avec des parties n'est en place, le même
interrupteur change le son lui-même. Une partie garde ce avec quoi elle a été
capturée jusqu'à ce que vous appuyiez de nouveau sur son **Capturer**.

**Changement de programme : la partie**, sous les parties dans la fenêtre du
morceau et sous **Options**, permet aux boutons de patch d'un clavier d'avancer
dans les parties au lieu des sons (ou, avec **Changement de programme : le morceau**,
dans la set list) ; la section suivante dit exactement ce que fait un changement
de programme avec chaque réglage.

Un morceau avec piste d'accompagnement suit l'horloge de la piste : la même
fenêtre montre une ligne de temps des fichiers au-dessus des parties, chaque
partie y commence à un moment donné (voir *Les parties sur la ligne de temps, et
les vamps*), et une partie demandée arrive à la fin de la partie en cours, à la
mesure suivante ou au temps suivant, selon le réglage
**Une partie demandée commence** du morceau (voir *Quand un changement de partie prend effet*). Capturer et Actions fonctionnent comme pour un morceau joué à la main.

### Ce que change un changement de programme

*En vidéo :* [Program Changes: a Sound, the Part, or the Song](https://youtu.be/IduFAPcfQls).

Un changement de programme MIDI (Program Change) est le numéro qu'un clavier
envoie quand vous appuyez sur un de ses boutons de patch ou de programme (ou que
vous les parcourez avec ses boutons +/-). Dans StageRig, il choisit une chose sur
trois, et un seul réglage décide laquelle, pour toute la configuration :
**Changement de programme : un son**, **Changement de programme : la partie** ou
**Changement de programme : le morceau**. Ce réglage est sous **Options ▸ Entrées**,
et le même se trouve sous les parties dans la fenêtre de chaque morceau. Quoi
qu'il choisisse, la barre d'état dit ce qu'il a fait -- *Keys, changement de
programme 2 (3 sur la plupart des appareils) : partie 3, Chorus* --, si bien que
le numéro de patch d'un appareil ne vous laisse jamais deviner.

Un changement de programme peut venir de n'importe quelle entrée, pas seulement
d'un clavier : les interrupteurs d'un pédalier MIDI en envoient aussi, et choisir
les morceaux au pied de cette façon est courant.

**Un son (par défaut) : le son de ce clavier, 000-127.** Le programme 12 venu du
clavier du haut met le clavier du haut sur son son 012, exactement comme si vous
choisissiez 012 dans la liste SONS. Les autres claviers continuent de jouer ce
qu'ils jouent, le morceau et sa partie restent où ils sont, et une piste
d'accompagnement continue. C'est ainsi que se comporte un synthé matériel, et
c'est le bon choix quand vous pensez en sons : chaque clavier en a 128, et vous
les appelez par leur numéro.

**La partie : la partie du morceau en cours, sur tous les claviers.** Le
programme 1 va à la première partie du morceau, le 2 à la deuxième, et ainsi de
suite -- sur tous les claviers à la fois, puisqu'une partie dit ce que joue chaque
clavier. Peu importe quel clavier l'a envoyé. Les mêmes boutons de patch veulent
alors dire intro, couplet, refrain, quel que soit le morceau en place. Quand aucun
morceau n'est en place, ou que le morceau n'a pas de parties, un changement de
programme choisit plutôt un son. Dans un morceau avec piste d'accompagnement, il
demande la partie comme le fait **Aller**, et la partie arrive selon le réglage
**Une partie demandée commence** du morceau (voir *Quand un changement de partie prend effet*). Il compte les parties du morceau comme la fenêtre les numérote : si la
première partie commence un peu après le début de la piste, le passage qui la
précède n'est pas une partie, et le programme 1 est toujours la première partie.

**Le morceau : le morceau de la set list.** Le programme 1 va au premier morceau
de la set list en cours, le 2 au deuxième, et ainsi de suite, depuis n'importe
quel clavier -- c'est ainsi que beaucoup de musiciens mènent un concert, le
patch 5 voulant dire le cinquième morceau. Quand aucune set list n'est choisie,
les numéros comptent plutôt dans la liste des morceaux ; s'il n'y a aucun morceau,
un changement de programme choisit un son.

Quand la partie ou le morceau est choisi, un numéro au-delà du dernier ne fait
rien du tout, et la barre d'état le dit : un appui malencontreux ne peut pas vous
faire sortir du morceau.

**Ce qu'un changement de programme ne fait jamais :** il ne modifie jamais un son
tel qu'enregistré. Une partie joue ses sons avec ses propres instruments et
effets allumés ou éteints, et choisir le son par un autre moyen le joue comme
enregistré.

**Quels changements de programme comptent**, clavier par clavier, sur son entrée
(voir *Entrées*) : **Répondre aux changements de programme** décoché les ignore
tous pour ce clavier ; **Sur canal** dit sur quel canal ils arrivent. Un clavier
qui envoie un changement de programme quand on l'allume, ou quand vous choisissez
un de ses propres sons, fait la même chose que si vous appuyiez sur un bouton --
décochez **Répondre aux changements de programme** si cela vous gêne. Les
changements de programme contenus dans les fichiers MIDI d'une piste
d'accompagnement sont à part : ils choisissent ce que joue chaque partie MIDI
(voir *Fichiers MIDI*), pas les sons de vos claviers, ni les parties du morceau,
ni le morceau.

**Les claviers qui comptent à partir de 1.** Beaucoup de claviers affichent leurs
patches de 1 à 128 et envoient 0-127, si bien que le bouton marqué 7 envoie 6 :
quand on choisit des sons, c'est le son 006 de StageRig, et quand on choisit des
parties ou des morceaux, c'est le sixième -- la barre d'état montre lequel.

| Vous voulez | Réglez |
| --- | --- |
| Que les boutons du clavier appellent des sons, un clavier à la fois | **Changement de programme : un son** |
| Que les boutons du clavier soient intro, couplet, refrain dans tous les morceaux | **Changement de programme : la partie**, et des parties dans chaque morceau |
| Que les boutons du clavier soient les morceaux de la set list | **Changement de programme : le morceau**, et une set list |
| Un clavier dont StageRig doit ignorer les changements de programme | **Répondre aux changements de programme** décoché sur son entrée |
| Passer au morceau suivant avec une pédale | une pédale ou un bouton **Morceau suivant** sous **Contrôles** |

## Les partitions sur le pupitre

*En vidéo :* [A Chart for Every Player](https://youtu.be/4nIGup4UY14) met une grille d'accords, un conducteur et une
tablature de guitare sur un même morceau, donne à la trompette sa propre partie, et passe les trois dans une autre tonalité.

Un morceau peut porter sa partition -- une lead sheet, un scan, une grille
d'accords tapée au clavier -- et la tablette l'affiche. Appuyez sur
**Partition... ▸ Joindre un fichier...** sous la liste des morceaux, ou déposez
un fichier sur un morceau. Les fichiers PDF, PNG, JPEG, GIF et WebP sont
acceptés, le texte brut (`.txt`) s'affiche tel quel dans une police à chasse
fixe, et un fichier ChordPro (`.cho`, `.crd`, `.chopro`, `.chordpro`) voit ses
accords placés au-dessus des paroles. Une grille ChordPro qui indique sa tonalité
(`{key: G}`) s'affiche dans la tonalité du morceau quand il en a une
(**Tonalité...** sur le morceau) -- dans la tonalité où il est joué, quand sa
transposition déplace la partition : les accords bougent, pas les paroles, et le
fichier reste tel qu'il a été écrit, si bien qu'une seule grille sert au morceau
dans n'importe quelle tonalité. Un accord hors de la gamme de la tonalité est
orthographié comme les musiciens l'écrivent : G dans la tonalité de A devient B♭
en C, pas A♯. Un morceau peut en avoir plusieurs ; elles apparaissent en onglets.
**Partition... ▸ Retirer <nom>** en enlève une du morceau.

**De la musique écrite qui suit la tonalité.** Un fichier MusicXML (`.musicxml`,
`.mxl` ou `.xml`) -- ce qu'un logiciel de notation enregistre avec
**Export ▸ MusicXML** -- est dessiné en pages de notation, sur la tablette et dans
la fenêtre de partition, et tourné page par page comme un PDF. Quand le morceau a
une tonalité, les pages sont dessinées dans celle-ci : les notes, l'armure et les
symboles d'accords se déplacent tous ensemble, et quand vous changez la tonalité,
ou jouez le morceau dans une autre ce soir avec la transposition qui déplace la
partition, le pupitre montre la nouvelle tonalité un instant plus tard. Rien
d'autre à installer, et le fichier reste tel qu'il a été écrit. Une page contient
ce que contient une page imprimée ; un conducteur à beaucoup d'instruments est
dessiné plus petit, comme l'est un conducteur imprimé, pour qu'une ligne contienne
plusieurs mesures. Servez-vous de **+** sur la page de partition pour agrandir les
notes.

La musique est déplacée depuis la tonalité que montre sa première armure vers la
tonalité qui a l'armure du morceau -- pour un morceau en mineur, son relatif
majeur --, si bien qu'un air écrit avec un bémol et joué dans un morceau réglé sur
ré mineur reste où il est, et que le même air dans un morceau réglé sur mi mineur
monte d'un ton. Elle prend le chemin le plus court, vers le haut ou vers le bas,
jamais plus d'une demi-octave. Un morceau sans tonalité montre la musique comme
écrite. Un PDF ne peut pas faire cela : c'est une image de la page ; si vous
voulez une partition qui suit la tonalité, exportez donc du MusicXML depuis le
logiciel qui l'a faite.

**Une seule partie tirée d'un conducteur.** Un fichier MusicXML qui contient
plusieurs instruments -- un conducteur complet -- peut s'afficher en entier ou un
instrument à la fois : des boutons au-dessus de la page sur une tablette
(**Conducteur**, puis chaque instrument), une liste au-dessus de la page dans la
fenêtre de partition. Un seul export du conducteur sert donc à tout le groupe ;
inutile d'exporter chaque partie. Une partie est dessinée la première fois que
quelqu'un la demande, ce qui prend un instant.

La partie d'un instrument transpositeur est dessinée comme la lit la personne qui
en joue : pour un morceau en do, celle d'une trompette en si bémol est en ré et
celle d'un saxophone alto en la, chacune avec sa propre armure, et elles suivent
la tonalité du morceau à partir de là. Le fichier doit dire comment l'instrument
transpose, ce que font les logiciels de notation quand le conducteur est exporté
en hauteurs écrites. Ce qui manque à une partie tirée d'un conducteur, c'est la
mise au propre qu'un logiciel de notation donne à une partie exportée : les longs
silences sont affichés mesure par mesure.

**Des tablatures de guitare qui suivent la tonalité.** Un fichier Guitar Pro
(`.gp`, `.gpx`, `.gp5`, `.gp4`, `.gp3`) est dessiné en pages de notation avec la
tablature en dessous, sur les tablettes et dans la fenêtre de partition de
l'ordinateur, comme la musique écrite. Il s'affiche une partie à la fois : un
fichier contient en général tout le groupe ; des boutons au-dessus de la page
choisissent donc la partie sur une tablette (chacune se souvient de la sienne),
et une liste au-dessus de la page la choisit dans la fenêtre de partition. Quand
le morceau a une tonalité, la partition est dessinée dans celle-ci, de la même
façon que la musique écrite : l'armure, les notes sur la portée et les noms
d'accords se déplacent toujours, et la tablature se déplace comme on le ferait à
la guitare :

- **Vers le haut**, les numéros de case restent comme écrits et la page indique
  **Capo fret 2** (ou 3, ou 5) : les positions que vous connaissez, un capo, la
  nouvelle tonalité. Ou choisissez **Déplacer les frettes** dans **En montant**,
  à côté de **Écrit en** : il n'y a alors plus de capo et ce sont les numéros de
  case eux-mêmes qui montent, chaque note sur sa propre corde, une corde à vide
  devenant une corde frettée. Cela convient à une ligne mélodique ; un capo
  convient aux accords ouverts. Une partie qui dépasserait la 24e case garde le
  capo. Le choix est celui de la partition, pour tous les écrans.
- **Vers le bas**, les numéros de case descendent, une note passant à la corde
  voisine quand elle tomberait sous le sillet. Quand c'est impossible -- la partie
  utilise sa corde à vide la plus grave, ou un accord s'étalerait hors de portée
  --, les numéros de case restent comme écrits et la page dit plutôt comment
  faire : un capo sur le reste du chemin jusqu'à l'octave quand il tombe à la
  septième case ou plus bas, et sinon les cordes accordées plus bas, qu'elle liste
  en tête de page.

**Dites dans quelle tonalité la tablature est écrite.** Une tablature suit la
tonalité du morceau depuis la tonalité où elle est écrite, et les fichiers des
sites de tablatures n'en indiquent souvent aucune. Un tel fichier est affiché
exactement comme écrit jusqu'à ce que vous disiez sa tonalité : choisissez-la dans
**Écrit en** (C / Am, G / Em et ainsi de suite), au-dessus de la tablature sur une
tablette ou dans la fenêtre de partition de l'ordinateur. La page montre alors
l'armure de cette tonalité, et se déplace depuis elle vers la tonalité du morceau.
Un fichier qui indique bien sa tonalité est cru sur parole ; choisissez une
tonalité dans **Écrit en** quand il indique la mauvaise. Le choix est gardé avec
la configuration, et toutes les tablettes dessinent d'après lui.

Une partie sans frettes, un piano ou une voix, voit simplement ses notes
déplacées ; on ne touche pas à la batterie. Les pages sont dessinées par StageRig
lui-même, la première fois qu'une tonalité est demandée, et gardées à côté du
fichier : rien à installer, ni navigateur ni internet nécessaires. Une longue
tablature à plusieurs parties prend une seconde ou deux la première fois.

**Plus grand et plus petit.** Une partition qui est une image -- les pages d'un
PDF, une image, de la musique écrite, une tablature -- a **-** et **+** en haut de
la page de partition de la tablette. Chaque tablette garde sa propre taille.
Agrandie au-delà de l'écran, la page défile latéralement, et on tourne ses pages en
touchant le tiers gauche ou droit de la page ou avec **Préc.** et **Suivant**. La
fenêtre de partition de l'ordinateur a ses propres **-**, **+** et **Ajuster**.

**Une partition pour chaque musicien.** Un groupe lit des pages différentes : le
violoncelle veut la partie de violoncelle, la trompette celle de trompette. Donnez
chaque partition à son pupitre, et chaque tablette ouvre la sienne.

- **Dites à qui est une partition.** Ouvrez-la dans la fenêtre de partition
  (**Partition... ▸ Ouvrir <nom>...**) et choisissez dans **Pour**, en haut à
  droite : prenez un pupitre déjà utilisé, ou tapez-en un nouveau -- Cello,
  Trumpet, Violin 1 -- et appuyez sur Entrée. **Tous** la reprend. Pour une
  tablature Guitar Pro ou un conducteur MusicXML, qui contiennent tout le groupe
  dans un seul fichier, **Pour** vaut pour la partie affichée : choisissez la
  partie dans sa liste, puis à qui elle est.
- **Dites de quel pupitre est une tablette.** Sur la page de partition de la
  tablette, choisissez-le dans **Je joue…** dans la barre du haut. La tablette
  s'en souvient. Cela apparaît dès qu'une partition a été donnée à un pupitre.
- Dès lors, **Partition** ouvre la partition de cette personne, et avec **Suivre**
  activé, quand la set list passe au morceau suivant, la page passe à sa partition
  pour ce morceau. On peut toujours toucher l'onglet d'une autre partition ; elle
  reste jusqu'au changement de morceau.

Une partition que personne n'a attribuée est trouvée par son nom : un fichier
appelé `Superstition - Cello.pdf`, ou une partie nommée Cello dans une tablature
ou un conducteur, est celle du pupitre Cello. Dites-le dans **Pour** quand les
noms ne correspondent pas (Vln 1, Violin I). Quand un morceau n'a rien pour le
pupitre de la tablette, la première partition s'affiche et le titre dit qu'il n'y
a pas de partition pour lui.

On peut aussi dire à une tablette quel est son pupitre par son adresse : ajoutez
`&stand=Cello` au lien par lequel elle ouvre StageRig, et mettez-le en signet.

Le fichier est copié, pas simplement référencé : il va dans un dossier à côté de la
configuration et portant son nom -- `MySetup.stagerig.json` garde ses partitions
dans `MySetup.stagerig.charts/` --, si bien que les deux peuvent être déplacés ou
sauvegardés ensemble, et **Enregistrer sous...** emmène le dossier. Retirer une
partition d'un morceau laisse le fichier dans le dossier.

Un PDF est converti en images de pages quand on le joint, si bien que toute
tablette le tourne page par page : touchez le tiers droit de la page ou balayez
vers la gauche pour la page suivante, le tiers gauche ou balayez vers la droite
pour la précédente ; **‹ Préc.** et **Suivant ›** font la même chose, avec le
nombre de pages entre les deux, et **← StageRig** ramène en arrière. Il faut pour
cela le paquet `poppler-utils` ; sans lui, la tablette fait défiler le PDF.

### Les partitions sur l'ordinateur portable

**Partition... ▸ Ouvrir <nom>...** ouvre la partition dans sa propre fenêtre sur
l'ordinateur portable, pour la parcourir avant le concert : un PDF page par page
(**< Page**, **Page >**, les flèches du clavier), une image, **-** / **+** /
**Ajuster** pour la taille, et **Ouvrir hors de StageRig...** pour tout le reste.
Un morceau qui a plusieurs partitions les montre en onglets.

Une partition tapée au clavier -- texte brut ou ChordPro -- s'ouvre avec son texte
à gauche et, à droite, la page telle que le pupitre la montrera : on peut donc
corriger un accord dans la loge. Modifiez, regardez la page suivre, appuyez sur
**Enregistrer** (Ctrl+S). La tablette affiche désormais la version enregistrée.
**Partition... ▸ Nouvelle grille d'accords...** en commence une à partir de
quelques lignes qui montrent la manière ChordPro : les accords entre crochets
devant la syllabe sur laquelle ils tombent, `{title: ...}`, `{subtitle: ...}` et
`{comment: ...}` pour les titres ; une ligne sans crochets n'est que des paroles.

**Partition... ▸ Nouvelle grille d'accords à partir du texte copié** en crée une à
partir d'une grille tapée comme on les trouve sur le web, avec les accords sur
leur propre ligne au-dessus des paroles. Sélectionnez les accords et les paroles
là où vous les avez trouvés, copiez, et choisissez cette commande : chaque accord
va dans les paroles en dessous de lui, un titre `[Verse]` devient un titre, et la
grille s'ouvre dans l'éditeur. Sa ligne `{key: ...}` est devinée d'après les
accords -- vérifiez-la, puisque c'est *depuis* cette tonalité que la grille est
déplacée quand le morceau est dans une autre. Une tonalité mineure et son relatif
majeur comptent pour le même endroit : une grille en F♯m n'est pas déplacée pour
un morceau en A. Si un accord est décalé d'une syllabe, c'est que le texte copié
était espacé ainsi ; déplacez son crochet.

**Partition... ▸ Trouver des accords sur le web...** ouvre votre navigateur sur une
recherche des accords du morceau. Choisissez la version à laquelle vous vous fiez,
sélectionnez ses accords et ses paroles, et copiez-les. Quand vous revenez à
StageRig, il demande s'il doit créer la grille avec ce que vous avez copié : un
seul appui, et elle est sur le morceau. StageRig ne va rien chercher de lui-même --
savoir quelle version est la bonne, c'est à vous d'en juger.

Écrire de la notation -- une partition avec des portées -- est un travail pour
MuseScore ou un logiciel du même genre ; exportez-en le PDF et joignez-le.

Sur la tablette, un morceau qui a une partition affiche un bouton **Partition** sur
sa ligne. Il ouvre la partition dans son propre onglet, qui **suit la set list** :
quand le morceau change -- depuis une pédale ou la tablette --, l'onglet passe à la
partition du nouveau morceau, et le dit quand celui-ci n'en a pas. Appuyez sur
**Suivre** pour le fixer plutôt au morceau que vous regardez. Les notes de scène
d'un morceau restent l'endroit où mettre une tonalité ou un décompte ; une
partition est faite pour ce qui ne tient pas sur une ligne.

## Pistes d'accompagnement

*En vidéo :* [Backing Tracks and Vamps](https://youtu.be/uqAeEp8-8nw) montre
ce chapitre en situation de jeu : les parties d'un fichier MIDI, le tempo d'une
piste audio, le décompte et le clic, les parties sur la ligne de temps, les vamps
et les pédales.

Un morceau peut apporter une piste d'accompagnement : des fichiers audio qui jouent
ensemble -- un mix complet, ou la batterie, la basse et les nappes séparément, plus
un clic et des repères parlés pour vos in-ears -- et des fichiers MIDI, dont les
parties jouent sur les instruments de votre choix.

**Parties et piste d'accompagnement...**, sous la liste des morceaux, ouvre la
fenêtre du morceau ; la piste est sous **PISTE D'ACCOMPAGNEMENT**, en dessous des
parties. **+ Ajouter audio ou MIDI...** ajoute des fichiers WAV, AIFF, FLAC, Ogg ou
MP3, ou des fichiers MIDI (ou déposez-les sur le morceau dans le panneau des
morceaux). Comme les partitions, ils sont copiés dans le dossier à côté de la
configuration : la configuration et ses pistes voyagent donc ensemble. Ajouter un
fichier sélectionne aussi le morceau, si bien que **Lecture** le joue tout de suite.

![Piste d'accompagnement d'un morceau : trois pistes audio séparées sur la sortie principale, un fichier MIDI dont les claviers, la basse et la batterie jouent sur General MIDI et dont les cordes jouent le son Strings de Upper, et les parties sur une ligne de temps de formes d'onde et de notes, avec l'intro marquée comme vamp](images/backing-track.png)

### Fichiers audio

- **Sortie** -- la sortie sur laquelle il joue. Les fichiers passent par les effets
  master et le volume de cette sortie, comme tout ce qui s'y trouve. Mettez le
  fichier de clic et de repères sur votre sortie in-ears et nulle part ailleurs,
  et le public ne l'entend jamais.
- **Niveau** -- en dB, et on peut le changer pendant que la piste joue.
- **X** enlève le fichier du morceau ; il reste dans le dossier.

### Fichiers MIDI

Un fichier MIDI est un musicien de plus dans le groupe : il joue des **parties** --
les canaux qu'il utilise, chacun avec le nom que le fichier lui donne -- et c'est
vous qui dites sur quoi joue chaque partie. Sous le fichier, la fenêtre les liste :

```
demo.mid                                  [Modifier les notes...] [X]
   Ch 1   Piano     [Acoustic Grand Piano · General MIDI]    0.0 dB  [M]
   Ch 2   Bass      [Fingered Bass · General MIDI]           0.0 dB  [M]
   Ch 5   Strings   [Upper: Big Strings]                     0.0 dB  [M]  [Fenêtre]
   Ch 10  Drums     [Standard kit · General MIDI]            0.0 dB  [M]
```

1. **Un nouveau fichier joue sur le lecteur General MIDI** avec les instruments
   qu'il demande : la batterie sur le canal 10, la basse, les cordes, ce que dit le
   changement de programme de chaque canal. Rien à régler. Les sons du lecteur
   viennent d'une soundfont, un fichier de sons General MIDI : GeneralUser GS,
   livrée avec le pack gratuit StageRig Plugins, ou à défaut celle qu'installe votre
   distribution. **Options ▸ Sons et plugins ▸ Choisir une soundfont...** en met une
   autre à la place. Sans lecteur ou sans soundfont, la fenêtre des parties le dit,
   et les parties peuvent en attendant jouer sur vos propres instruments.
2. **Cliquez sur le son d'une partie pour le changer.** Le menu propose :
   l'instrument General MIDI que demande le fichier (la première entrée) ;
   **Un autre instrument General MIDI** ou un autre kit ; **vos sons**, clavier par
   clavier -- **Sons de *Upper* ▸ 003 Big Strings** -- et, à la fin de la liste de
   chaque clavier, **Ce que joue *Upper*** ; **Un appareil MIDI** directement depuis
   son port (un synthé matériel, un contrôleur de lumières) ; tout ce qui est
   **Déjà dans ce morceau** ; ou **Rien**, qui fait taire la partie tout en la
   laissant dans le fichier. Avec une entrée micro, il y a aussi
   **L'Harmonie ou le Vocodeur sur *Vocal mic*** -- la partie ne produit aucun son
   elle-même, et la voix chante ses notes (voir *L'harmonie à partir du fichier MIDI
   d'un morceau*). Un instrument par partie. Vos sons sont là où ils sont déjà -- le
   plugin avec son patch, le partage du clavier et la superposition -- et une partie
   va donc directement à l'un d'eux.
3. **Niveau** est le niveau de la partie : 0 dB, c'est comme dans le fichier, et un
   double-clic y ramène. **M** coupe la partie -- celle que vous allez jouer
   vous-même.
4. Une partie posée sur un de vos sons joue ce son tel quel, quel que soit le son du
   clavier lui-même : la partie de cordes peut jouer *Upper: Big Strings* pendant
   que vous jouez du piano sur Upper. Le son reste chargé aussi longtemps qu'une
   partie le nomme. Pour changer ce qu'il joue, modifiez ce son, là où vous le
   faites toujours. Une partie sur un plugin a **Fenêtre** ; une partie sur un
   appareil MIDI a **Rappel de patch...** pour la banque et le programme à lui
   envoyer.
5. **Modifier les notes...** ouvre un piano roll pour les notes du fichier :
   déplacer, redimensionner, ajouter (double-clic), supprimer, changer les
   vélocités. **+ Partie** commence une nouvelle partie sur un canal que le fichier
   n'utilise pas ; **Grille** règle la grille ; **Lecture** joue la piste du morceau
   depuis le repère vert -- c'est le fichier enregistré : appuyez donc sur
   **Enregistrer** pour entendre vos modifications ; **Annuler** et **Rétablir**
   sont là aussi. Si vous fermez avec des modifications non enregistrées, StageRig
   demande **Enregistrer** ou **Abandonner**. La première version du fichier est
   gardée à côté de lui en *.orig.mid* ; pour y revenir, remplacez vous-même le
   fichier par cette copie.

![Le piano roll : les quatre parties du fichier listées en haut avec ce sur quoi chacune joue, les notes de la ligne de basse sous les repères de partie du morceau, et leurs vélocités en dessous](images/piano-roll.png)

Les notes suivent les parties, les vamps et les sauts du morceau comme le fait
l'audio, toutes les notes sont relâchées quand la piste s'arrête ou saute, et
partir d'une partie au milieu met le lecteur General MIDI dans l'état que le
fichier avait choisi à ce moment-là. Vos propres instruments gardent leurs patches,
quoi que dise le fichier.

Sur la tablette, les mêmes parties apparaissent sous **Instruments de la piste** dans la barre de
lecture, pour en couper une ou ouvrir son plugin depuis le pupitre (voir *La
tablette*).

### Le son de l'entrée Piste d'accompagnement

Pour ajouter des effets à l'instrument d'un fichier MIDI, ou les voir tous d'un
coup, choisissez **+ Ajouter ▸ Afficher ici les instruments de la piste d'accompagnement**
sous ENTRÉES et sélectionnez la ligne **Piste d'accompagnement** qu'elle ajoute. La
ligne dit pour quel morceau elle joue et combien d'instruments a ce morceau.
INSTRUMENTS les montre, avec leurs effets, leurs chaînes MIDI et tout ce qu'a
d'autre un instrument. Ce sont des instruments ordinaires dans un son que StageRig
crée pour le morceau sur cette entrée -- vous ne choisissez jamais son numéro, c'est
le morceau qui le fait. La fenêtre des parties est le chemin court vers la même
chose. Pour retirer complètement l'instrument d'une partie, appuyez ici sur son
**X**. **- Retirer** sur la ligne, ou la même commande de menu une nouvelle fois,
range la ligne ; rien n'est supprimé.

**Décompte** fait entendre un certain nombre de temps de clic au tempo du morceau
avant le départ des fichiers : **Pas de décompte** ou **1** à **8 temps**. **Clic**
ajoute un métronome tout au long du morceau, accentué sur le temps 1 de chaque
mesure (**4 temps par mesure**, sauf indication contraire), qui suit la piste dans
les vamps et les sauts. Les deux sont **Entendu sur** la sortie que vous choisissez
-- en général les in-ears, où le public ne les entend jamais. Un morceau sans
fichiers mais avec un clic est un simple métronome : Lecture le fait tourner au
tempo du morceau jusqu'à Arrêter. La barre de lecture de la tablette a un bouton
**Clic** pour l'allumer ou l'éteindre depuis le pupitre.

Quand un enregistrement ne commence pas sur le temps -- une respiration, une levée
--, réglez **Premier temps** (voir *Trouver le tempo* plus bas), et le clic, le
décompte et les barres de mesure s'alignent tous dessus : le dernier clic du
décompte tombe un temps avant le premier temps de la musique.

### Jouer les fichiers à un autre tempo, ou dans une autre tonalité

Dès qu'un morceau connaît le tempo auquel ses fichiers ont été faits (**Fichiers à**,
que **Trouver le tempo** remplit), ses fichiers suivent le tempo du morceau : réglez
le morceau sur 110 là où les fichiers sont à 117,4 (**Modifier...** sur le morceau),
et ils jouent étirés à 110, batterie, basse et tout le reste, avec le clic et les
barres de mesure. La fenêtre le dit (*fichiers étirés de -6 %*).
**Transposer aussi les fichiers, comme le morceau** déplace les fichiers du nombre
de demi-tons dont le morceau est transposé (**Modifier...** sur le morceau) : la
hauteur de l'audio et les notes des fichiers MIDI (sauf le canal 10, la batterie),
si bien qu'un seul réglage descend tout le groupe d'un ton pour la voix. Chaque
fichier a une case **Suit la tonalité**, cochée sauf si vous la décochez : décochez-la
pour un fichier qui doit rester tel quel -- une batterie dans un fichier MIDI sur un
autre canal, une boucle de batterie audio, un effet sonore, une partie déjà
enregistrée dans la nouvelle tonalité. C'est un décalage à partir de là où sont les
fichiers, rien n'a donc besoin de connaître leur tonalité ; si le morceau n'est pas
transposé, cela ne fait rien, et la fenêtre le dit. L'un ou l'autre changement fait
relire les fichiers, ce qui prend quelques secondes : faites-le donc à la balance,
pas entre le couplet et le refrain.

L'étirement est celui de StageRig lui-même et ne demande rien à installer. Il est
fait pour les changements dont un concert a besoin -- quelques pour cent de tempo,
quelques demi-tons --, et une piste poussée loin de sa propre vitesse commence à
baver, comme avec toute méthode de ce genre. Laissez **Fichiers à** vide, et les
fichiers jouent exactement comme ils sont.

### Trouver le tempo

Sous **Tempo**, la fenêtre dit quel tempo utilise le morceau : le sien, ou le tempo
du moment, quel qu'il soit, quand le morceau n'en fixe pas (**Modifier...** sur le
morceau le règle à la main). **Trouver le tempo dans l'audio...** écoute le plus
long fichier audio du morceau et revient avec son tempo et l'endroit où tombe le
premier temps d'une mesure -- *123.4 bpm, avec le premier temps d'une mesure à
0:00.42* --, et demande avant de s'en servir. **L'utiliser** règle le tempo du
morceau et **Premier temps**, et le clic, le décompte et les barres de mesure de la
ligne de temps suivent.

Cela marche sur les enregistrements au tempo régulier, c'est-à-dire presque toutes
les pistes d'accompagnement. Une piste qui accélère, ralentit ou respire reçoit le
tempo qu'elle garde la plupart du temps, et la fenêtre le dit (*un temps peu
marqué : vérifiez-le avec le clic*). La moitié ou le double, c'est la seule chose
qu'aucun détecteur ne peut trancher -- un backbeat à 168 est aussi un 84 lent -- ; si
le groupe le compte deux fois plus vite ou deux fois moins vite, **x2** et **/2**
corrigent donc le tempo d'un seul appui. Si l'accent tombe sur le mauvais temps de
la mesure -- le clic dit *un* là où le groupe dit *trois* --, **< temps** et
**temps >** déplacent le premier temps d'un temps à la fois. On peut aussi taper
**Premier temps**. Les fichiers MIDI apportent leur propre tempo et n'ont besoin de
rien de tout cela.

Les fichiers d'un morceau sont lus en mémoire quand on sélectionne le morceau, pour
pouvoir sauter et boucler sans trou ; la ligne à côté de **Lecture** indique
*chargement* jusqu'à ce qu'ils soient prêts, et un appui sur Lecture avant cela
démarre dès qu'ils le sont.

### Les parties sur la ligne de temps, et les vamps

Dès qu'un morceau a une piste d'accompagnement, sa fenêtre dessine la piste dans le
temps, au-dessus des parties : chaque fichier audio sous sa forme d'onde, chaque
fichier MIDI sous ses notes, avec une règle en minutes et secondes et, quand le
tempo du morceau est connu (un fichier MIDI apporte le sien ; un fichier audio
utilise celui du morceau), les numéros de mesure aussi. Les parties sont posées
au-dessus sous forme de blocs nommés, chacun allant jusqu'au suivant ; ce qui vient
avant la première est une partie à part entière, *Début*.

- **Cliquez** sur la ligne de temps pour y placer le repère vert ; **Lecture** (ou
  Espace) joue la piste depuis le repère : vous pouvez ainsi chercher l'endroit à
  l'oreille. **Arrêter** est le même bouton.
- **Double-cliquez** là où commence une partie pour en créer une, et donnez-lui un
  nom. Ou appuyez sur **+ Ajouter une partie** pendant que la piste joue, à
  l'instant où arrive le refrain ; à l'arrêt, cela marque le repère.
- **Faites glisser** le drapeau d'une partie pour la déplacer. Il se cale sur la
  barre de mesure la plus proche quand il en est près ; maintenez Alt pour le
  déplacer librement. Les flèches du clavier décalent une partie sélectionnée d'un
  dixième de seconde (Maj : une seconde).
- **Double-cliquez** sur une partie pour la renommer. Un **clic droit** dessus donne
  **Vamp**, **Aller** et **Retirer** ; Suppr retire celle qui est sélectionnée. La
  liste des parties sous la ligne de temps montre les mêmes parties avec leurs
  temps, pour en taper un exactement.
- **Ctrl+molette** zoome autour de la souris, la molette fait défiler, **-** / **+** /
  **Ajuster** font la même chose avec les boutons.

#### Ce que fait une partie quand le morceau y entre

Chaque partie peut porter une feuille de conduite : faites un clic droit dessus sur
la ligne de temps (ou appuyez sur son bouton **Actions...** dans la liste), et
**+ Ajouter...** propose, avec les mots de la configuration elle-même :

- **Mettre un clavier sur un son** -- Upper sur *012 Big Strings* quand arrive le
  refrain, pour que vos mains ne quittent jamais les touches.
- **Couper** ou **rétablir une partie des fichiers MIDI** -- la partie de piano se
  joue toute seule dans le couplet et vous revient dans le refrain.
- **Contourner un effet** ou **activer un effet** -- le delay seulement dans le solo.
- **Éteindre un instrument** ou l'**allumer**, ou **régler le niveau d'un instrument**
  (tapé en dB) -- les cordes pour le refrain, un peu sous le piano.
- **Passer un instrument à un de ses presets** -- la liste du plugin lui-même. Cela
  vaut pour la partie : la partie ou le morceau suivant qui n'en a pas rend au
  plugin le réglage du son, et enregistrer garde celui du son.
- **Changer le tempo** -- pour les delays et les arpèges ; les parties sans tempo à
  elles reviennent à celui du morceau.
- **Envoyer du MIDI à un appareil** -- un changement de programme, un contrôleur ou
  une note vers une console lumière ou un synthé matériel : la partie 5 quand
  commence le pont. L'éditeur est le même que celui des actions d'un son (*Les
  actions d'un son*) ; **Modifier...** sur la ligne la change.

Elles se déclenchent à l'instant où le morceau entre dans la partie : au départ de la
lecture, lors d'un saut, ou en y arrivant en jouant. Une vamp qui tourne ne les
déclenche pas de nouveau. Dans un morceau joué à la main, **Aller** sur la partie
les fait toutes maintenant, pour les entendre ou les voir ; sur une piste
d'accompagnement, Aller va à la partie, et elles se déclenchent quand la piste y
arrive ; **Envoyer**, à côté d'un ordre MIDI, envoie celui-là à son appareil, pour
vérifier qu'il répond. La partie montre combien elle en a. Retirer une partie retire
sa feuille.

Une partie **Vamp** se répète jusqu'à ce qu'on la libère : l'intro tourne pendant
que le chant parle au public, puis continue dans le couplet -- à la fin du passage
en cours, ou à la mesure ou au temps suivant si le morceau est réglé ainsi.
**Aller** va à une partie, en arrivant comme le morceau le dit (voir *Quand un changement de partie prend effet*) ; pendant que la piste joue, cliquer sur une partie de
la ligne de temps fait la même chose. Quand la piste est arrêtée, Aller fixe l'endroit
où commence la lecture. Retirer une partie ne touche jamais à la musique.

### Quand un changement de partie prend effet

Un morceau joué à la main change de partie à l'instant où vous le demandez : aucune
musique ne joue avec laquelle il devrait rester en mesure.

Un morceau avec piste d'accompagnement garde la piste en mesure ; un changement que
vous demandez -- **Partie suivante**, **Aller**, une partie touchée sur la tablette
ou cliquée sur la ligne de temps, un changement de programme quand
**Changement de programme : la partie** est choisi -- attend donc un moment musical.
Lequel, c'est le réglage **Une partie demandée commence** du morceau, à côté de
**+ Ajouter une partie** dans la fenêtre du morceau :

- **à la fin de la partie** (par défaut) -- le groupe termine la partie où il est,
  puis la piste va à la partie demandée. Rien n'est jamais coupé au milieu d'une
  phrase. Une vamp va au bout du passage en cours. Comme la piste passe d'elle-même
  à la partie suivante quand une partie se termine, Partie suivante sert ici surtout
  à quitter une vamp, et Aller à se rendre ailleurs : revenir au refrain, sauter un
  couplet.
- **à la mesure suivante** -- le saut se fait à la prochaine barre de mesure, où que
  l'on soit dans la partie. Le couplet bascule dans le refrain au prochain premier
  temps ; on quitte une vamp à la mesure suivante au lieu de la fin de son passage.
  Partie suivante devient « on passe à la suite maintenant ».
- **au temps suivant** -- la même chose, au temps suivant. Le plus rapide, et le plus
  susceptible de tomber en milieu de mesure : idéal pour des parties qui commencent
  sur n'importe quel temps, ou un morceau sans mesure régulière.

Les mesures et les temps sont ceux du morceau : son tempo, son **Premier temps**
(l'endroit où le temps 1 d'une mesure tombe pour la première fois dans les fichiers)
et son nombre de temps par mesure, tous réglés dans la même fenêtre sous
**PISTE D'ACCOMPAGNEMENT** -- le clic utilise la même grille : si le clic est juste,
les sauts le sont. Réglez cela d'abord ; si aucun tempo n'est fixé, c'est celui de
l'installation qui sert.

Pendant qu'un changement attend, le panneau des morceaux montre où il va
(*Verse 1:12 > Chorus*), la tablette entoure cette partie en orange avec la mention
*suivante*, et demander une autre partie le remplace. Les actions d'une partie (ses
sons, une partie de la piste d'accompagnement coupée, un effet de lumière) se
déclenchent quand la piste entre réellement dans la partie, pas quand vous la
demandez. Quand la piste arrive à la fin d'une partie sans que rien ait été demandé,
elle continue simplement dans la partie suivante, quoi que dise ce réglage.

Quand la piste est arrêtée, demander une partie fixe l'endroit où commence la
lecture.

### La jouer

La lecture commence là où commence le son : le silence en tête d'un fichier n'est
jamais joué, si bien qu'une piste exportée avec une mesure vide devant démarre à
l'instant où vous appuyez sur Lecture. Une amorce qui n'est pas silencieuse -- un
décompte discret enregistré dans le fichier, une respiration --, c'est à vous de la
couper : faites un clic droit sur la ligne de temps là où le morceau doit commencer
et choisissez **Commencer le morceau ici**, ou tapez le temps sous **Commence à**
(vide, on revient au premier son). Les parties situées avant ce point sont toujours
là, et on peut y aller ; le repère montre où commencera la lecture.

Sélectionner un morceau prépare sa piste mais ne la lance jamais : la lancer est
toujours un geste voulu. Ensuite, n'importe lequel de ces moyens la lance, et le même
l'arrête avec un court fondu :

- **Lecture**, en haut du panneau des morceaux (le bouton indique **Arrêter** pendant
  la lecture), qui montre aussi où en est la piste (*0:42 / 3:51*) ;
- la barre de lecture en haut de l'onglet Set list de la tablette ;
- une pédale : **Contrôles ▸ Lancer / arrêter la piste ▸ Apprendre**, puis appuyez
  sur la pédale. Elle marche sur n'importe quel clavier et canal, comme les pédales
  de morceau.

**Partie suivante**, à côté de Lecture, fait le travail d'une seule pédale : pendant
une vamp, il la laisse continuer (il indique alors **Finir la vamp**) ; sinon, il
demande la partie suivante, qui arrive comme le morceau le dit -- à la fin de la
partie, ou à la mesure ou au temps suivant (voir *Quand un changement de partie prend effet*). La tablette montre les parties en boutons sous sa barre de lecture --
touchez-en un pour y aller -- avec **Finir la vamp ▸** pendant une vamp, et une
pédale peut faire la même chose :
**Contrôles ▸ Partie suivante / fin de vamp**. Le panneau montre la partie où vous
êtes et celle qui est demandée (*Verse 1:12 > Chorus*), et, sous Lecture, un bouton
numéroté pour chaque partie : celle qui joue est allumée, celle qui est demandée est
dorée, et un appui demande cette partie, comme sur la tablette. Pour un morceau joué
à la main, le grand bouton de la tablette indique aussi **Partie suivante**, et sa
rangée contient les parties du morceau, qui changent à l'instant où on les touche
(voir *Les parties*).

Passer à un autre morceau arrête la piste qui joue. Quand aucune piste
d'accompagnement ne joue, les plugins reçoivent l'information que la musique tourne
toujours, depuis la mesure 1 au tempo en cours. Quand une piste d'accompagnement
démarre, la position saute à sa mesure 1 et la suit : un delay ou un arpégiateur
synchronisé au tempo tombe donc sur le temps de la piste -- réglez le tempo du
morceau sur celui de la piste.

## Lire l'affichage de scène

**Scène**, dans la barre d'outils, est la vue de concert, en haut de la fenêtre :
pour chaque entrée, le numéro de programme et le nom du son, assez grands pour
se lire depuis un pupitre pendant que vous jouez. Quand vous choisissez vos sons
par numéro sur le clavier, c'est là que vous vérifiez que le bon son est chargé.
Un son encore en chargement est marqué *...chargement*, ce qui explique un clavier
brièvement muet, et un son vide est grisé. Une entrée audio montre son
vumètre sous le nom du son.

Sous cet affichage se trouve une **façade** pour l'instrument du son : une rangée
de boutons, comme sur une workstation, pour façonner le son sans ouvrir sa
fenêtre. **Niveau** et **Pan** sont ceux de l'instrument lui-même (un double-clic les
ramène à 0 dB et au centre) ; viennent ensuite les huit boutons de la page
où se trouvent ceux du clavier -- les mêmes noms et les mêmes valeurs que sur les
écrans du clavier, tirés de l'unique disposition de l'instrument (*Ce que tournent les
boutons*, plus haut), avec le nom de la page et les flèches à côté de l'instrument. À la
question « quels boutons ai-je sous les yeux ? », il n'y a qu'une réponse, sur le portable,
sur le clavier et sur la tablette. Un son à plusieurs instruments montre une touche pour chacun
au-dessus des boutons ; appuyer sur l'une d'elles donne partout les boutons à cet instrument.
Faites un clic droit sur un bouton pour changer ce que tournent les boutons : c'est la fenêtre Boutons physiques
de l'instrument. Un paramètre à deux états -- lent/rapide d'une Leslie, percussion oui/non --
est ici un interrupteur, comme sur la tablette et sur l'écran du clavier, qui bascule d'un
clic ou d'un toucher ; sur le bouton rotatif du clavier, il bascule passé le milieu. Quand
la largeur ne suffit pas pour tous, Niveau et Pan cèdent leur place les premiers. Tourner un bouton
change aussitôt le paramètre dans le plugin ; un paramètre changé dans la fenêtre du plugin fait tourner le bouton.

**Concert**, dans la barre d'outils, est la vue Scène débarrassée des volets
d'édition : les entrées, les sons, les instruments et les contrôles disparaissent, et la fenêtre
devient l'affichage -- le son en lettres de trente centimètres -- avec une seule
façade dessous, sur toute la largeur, agrandie pour être lue et atteinte depuis un
pupitre : niveau, panoramique et les huit boutons de la page sur une rangée (deux rangées de quatre,
sans niveau ni panoramique, dans une fenêtre étroite). La façade est celle de l'entrée choisie,
et le clavier à l'écran aussi : cliquez sur l'affichage d'une entrée pour que ce soit elle
-- il indique *le clavier à l'écran joue celui-ci* -- puisque la liste des entrées
n'est plus là. Tout reste accessible dans la
barre d'outils ; un nouvel appui sur **Concert** ramène les volets.

## La tablette

**Tablette**, dans la barre d'outils, ouvre la fenêtre **Tablettes**, où l'on active le
**contrôle par tablette**. Cela démarre une petite application web sur votre réseau. Rien n'est
installé sur la tablette : c'est une page web, et un portable ou un téléphone sur le même
réseau fait aussi bien l'affaire. Elle a quatre onglets : **Set list** (l'ordre de passage
et la piste d'accompagnement), **Sons** (tous les sons de tous les claviers, avec
en haut celui où se trouve chaque clavier en ce moment, et sa façade),
**Contrôles** (ce que fait chaque pédale, bouton et interrupteur, dans les mêmes sections que le
panneau Contrôles du portable, à vérifier depuis le pupitre ; les fonctions auxquelles rien
n'est assigné se replient en une ligne par section, qu'on touche pour les voir ; l'apprentissage se
fait sur le portable) et **Mixage** (tous les niveaux, avec vumètres, et l'accordeur).
**TAP TEMPO** et **PANIQUE** sont dans l'en-tête.

*En vidéo :* [StageRig sur une tablette](https://youtu.be/C7c99W8Hcuc) connecte une tablette, choisit des morceaux,
des parties et des sons, tourne les boutons du portable depuis la tablette, se sert du mixage et ajoute un signet
pour la table de mixage des in-ears.

Le titre de l'en-tête est le nom de la configuration. Touchez-le pour **Enregistrer** la configuration,
l'**Enregistrer sous...** un autre nom, ou **en ouvrir une autre** parmi celles enregistrées dans
le même dossier sur l'ordinateur (le dossier personnel pour une configuration jamais enregistrée).
La configuration ouverte figure aussi dans la liste, marquée *ouverte maintenant* : la toucher
la ramène à son dernier enregistrement.
La tablette nomme une configuration, jamais un emplacement : pour un autre dossier, utilisez **Ouvrir...**
sur l'ordinateur. L'ouverture arrête le son pendant que les plugins se chargent, une confirmation est donc
demandée ; elle est impossible quand les modifications depuis la tablette sont désactivées dans la fenêtre
Tablettes.

![La set list sur la tablette : le morceau en cours en grands caractères, l'ordre de passage et une recherche](images/tablet-setlist.png)

La fenêtre Tablettes montre l'adresse et le code pour y arriver :

![La fenêtre Tablettes](images/tablet-control.png)

Le plus rapide est le code carré : visez-le avec l'appareil photo de la tablette et elle
ouvre la page de StageRig, sans adresse à taper ; une tablette qui n'est encore jamais
venue demande alors le code à six caractères, une seule fois. **Options ▸ Le concert ▸ Imprimer la liste des sons...** met le même code sur la feuille imprimée. Pour le taper vous-même, entrez
l'adresse une fois, puis le code à six caractères. La tablette retient le code,
qui ne change pas quand StageRig redémarre : un raccourci sur l'écran d'accueil continue donc
de marcher.

![Saisie du code sur la tablette](images/tablet-code.png)

Le contrôle par tablette reste activé d'un démarrage à l'autre : une tablette sur un pupitre continue de marcher
sans que personne ne retourne au portable. Le bouton **Tablette** est allumé tant
qu'il est actif, et ouvre dans tous les cas la fenêtre Tablettes : c'est là que l'on désactive le contrôle
par tablette. La même fenêtre contient le réseau wifi, l'autorisation ou non de modifier depuis une tablette,
et les signets.

Un changement fait depuis la tablette est un vrai changement de la configuration, exactement comme le même
changement fait sur le portable, et il s'enregistre de la même façon : par la sauvegarde automatique dans la minute environ, ou par
**Enregistrer** sur la tablette ou sur l'ordinateur.

Toute personne de votre réseau qui a le code peut changer vos sons. C'est le
bon niveau de précaution pour un outil de scène, et rien de plus : ne comptez pas dessus pour être en sécurité sur
un réseau auquel vous ne faites pas confiance.

`?tab=songs`, `?tab=programs`, `?tab=controls` ou `?tab=mixer` à la fin de l'adresse ouvre la page sur cet onglet,
pour un raccourci de l'écran d'accueil qui y mène directement.

### Set list

La tablette s'ouvre sur la set list : le morceau en cours en grand, avec ce que joue
chaque clavier et vos notes de scène, et le reste de l'ordre de passage
en compact. Touchez n'importe quel morceau pour y passer, ou utilisez **← MORCEAU PRÉC.** et **MORCEAU SUIVANT
→**. Quand il y a plus d'une set list, une rangée de boutons en haut choisit
celle qui est active. Tant qu'il n'y a pas de set list, tous vos morceaux sont listés.

Les morceaux qui ne sont pas dans la set list en cours sont listés dessous, sous
**MORCEAUX HORS DE CETTE SET LIST**, de A à Z. Touchez-en un et il joue -- il s'allume
à sa place, avec sa tonalité et ses notes -- pendant que la set list garde sa position : les
pédales reprennent donc là où elles en étaient. Un morceau que vous avez capturé mais pas encore placé
dans l'ordre reste un morceau que vous pouvez avoir envie de jouer. En toucher un le charge sans changer la
set list ni l'endroit d'où partent les pédales.

**Modifier**, à côté du champ de recherche, permet de gérer les set lists depuis le pupitre. La rangée des set
lists gagne **+ Nouvelle set list** ; celle qui est choisie reçoit **Renommer**, **Dupliquer**
(la set list du dernier concert avec trois changements) et **Supprimer** (les morceaux sont gardés).
Chaque morceau de la set list montre **▲ ▼ ✕** pour le déplacer ou le retirer, et chaque
morceau du dessous montre **+ Ajouter** pour le mettre à la fin -- tapez dans le champ de recherche pour
en atteindre un dans une longue liste. Chaque toucher prend effet aussitôt et toutes les autres tablettes
suivent. Dans ce mode, toucher une ligne ne lance jamais un morceau ; **Terminé** revient au
jeu. Le morceau en cours garde sa place quand la liste change autour de
lui. Dans le même mode, un morceau joué à la main gagne **+ Ajouter une partie** et
**Capturer cette partie** sur sa rangée de parties (un morceau qui n'a pas encore de parties a à la place **+
Première partie** à côté de Renommer, Dupliquer et Supprimer) : un morceau se construit ainsi depuis les claviers,
en répétition : réglez les sons, ajoutez une partie, réglez-les de nouveau, ajoutez-en une autre.

C'est l'ordinateur qui décide si l'on peut modifier quoi que ce soit depuis le pupitre : **Autoriser les modifications depuis
la tablette** dans la fenêtre Tablettes, activé par défaut. Désactivé, la tablette choisit
toujours les morceaux, les sons, les tonalités et les parties, mais **Modifier** a disparu, et l'on ne peut plus changer les set lists,
les parties ni les sons qu'appelle un morceau, ni ouvrir une autre
configuration -- pour un concert où la tablette
reste déverrouillée sur un pupitre et où un coup de coude ne doit pas réorganiser la soirée. Les boutons,
la tonalité du morceau, la piste et le tempo servent à jouer le concert, pas à le construire,
et marchent toujours.

Le champ **Trouver un morceau** cherche dans le nom, les notes de scène et les sons --
« piano » ou « 002 » trouve donc un morceau dont le nom vous échappe.

Quand un morceau est choisi, la barre de lecture en haut dit en un mot ce que fait
la piste -- **ARRÊTÉ**, **DÉCOMPTE**, **LECTURE**, **EN BOUCLE**
pendant une vamp, **CHARGEMENT** pendant que la piste se prépare (Lecture est gris jusque-là),
ou **PARTIES** pour un morceau joué à la main -- dans la couleur de cet état, à côté du nom du morceau et de l'endroit où
il en est (*Couplet · 1:12 / 3:40*). Le gros bouton dit ce que fera un toucher : **▶ Lecture**
ou **■ Arrêter**. Dessous, une barre se remplit à mesure que le morceau avance, avec un repère au début
de chaque partie. Les parties du morceau sont des boutons plus bas, dans l'ordre du morceau, et la
ligne en dessous dit ce que fait un toucher à cet instant :

- **À l'arrêt** : la partie entourée est celle où Lecture démarre. Touchez-en une autre pour
  partir de là.
- **En lecture** : la partie verte est celle qui joue. Touchez-en une autre pour y
  aller -- quand celle-ci finit, ou à la mesure ou au temps suivant, selon le réglage du
  morceau (la ligne sous les parties le précise) ; elle est entourée d'ambre, marquée *suivante*, et la
  barre montre où elle commence. Les parties déjà jouées sont atténuées.
- **En boucle** : une partie en vamp (↻) devient ambre pendant qu'elle se répète, et **Finir
  la vamp ▸** la laisse passer. Ce bouton garde sa place pour un morceau qui a une
  vamp : rien ne bouge sous votre doigt en plein morceau.

**Clic : oui** / **Clic : non** active ou coupe le métronome du morceau (voir
*Pistes d'accompagnement*). **Instruments de la piste** liste les parties des fichiers MIDI --
*Piano: Acoustic Grand Piano · General MIDI*, *Strings: Upper: Big Strings*
-- chacune avec **Muet** (pour la partie que vous jouerez vous-même ce soir) et, quand c'est un
plugin du son propre au morceau qui la joue, **GUI** pour ouvrir la fenêtre de ce plugin
sur la tablette comme n'importe quelle autre. Ce qui joue chaque partie se choisit sur le
portable, dans la fenêtre du morceau (Parties et piste d'accompagnement...) ; la tablette le lit.

### L'onglet Sons

**Sons** montre tous les sons de tous les claviers, avec une rangée de boutons de
groupe pour filtrer (**Sans groupe** pour les sons qui n'en ont pas) :

![La tablette montrant les sons des deux claviers, groupés par type, avec les boutons et les tirettes du Hammond sous le son en cours](images/tablet-app.png)

Le son en cours de chaque entrée est mis en évidence, et le grand numéro en haut
de chaque case est celui qu'un clavier enverrait comme changement de programme. Toucher un
son y passe immédiatement, et la page suit si vous changez
de son sur le portable.

**Panneau**, à côté de **GUI** dans l'en-tête de chaque clavier, replie la façade de ce
clavier, et la rouvre. Repliées, quatre claviers tiennent sur un écran ; la
tablette le retient pour chaque clavier, même quand la page est rechargée.

Quand le son en cours a plus d'un instrument, chacun est un interrupteur
sous le nom du son : allumé quand il joue, éteint et barré quand il
est coupé. Touchez-en un pour le basculer -- l'orgue sous un piano qui entre au refrain
et ressort ensuite. Un toucher change ce qui joue maintenant, comme l'interrupteur d'une partie de morceau ;
le son enregistré n'est pas modifié : choisir de nouveau le son (ou passer à la partie
suivante du morceau) ramène ce qui était enregistré. Les interrupteurs restent là quand la façade est
repliée, et toutes les tablettes et l'ordinateur les suivent. Les boutons d'instrument de la
façade elle-même sont autre chose : ils choisissent l'instrument que
règlent les boutons.

Sous la liste de programmes de chaque clavier se trouve sa **façade** : les mêmes boutons
que montre la vue Scène sur l'ordinateur et que montre le clavier sur ses écrans,
en curseurs qu'un pouce peut manier. D'abord l'instrument où sont les boutons du clavier
(des touches quand le son en a plusieurs : en toucher une lui donne les boutons
partout), son **Niveau** et son **Pan**, puis la page de huit boutons où ils
se trouvent, nommés comme les nomme la disposition de l'instrument, avec les flèches de page. Un
curseur déplacé au pupitre change aussitôt le paramètre ; un paramètre changé
ailleurs déplace le curseur une fois par seconde, sauf si un pouce est posé dessus.

Le bouton à côté du nom de l'instrument montre le son qu'il a en ce moment
(`♪ Crispy Pop Piano`), ou **♪ Sons…** quand aucun n'a été choisi. Touchez-le pour voir les sons de ce plugin, la
même liste que **Presets...** sur l'ordinateur : ceux que vous avez gardés, les sons
du plugin lui-même, les presets VST3 et les sons de l'éditeur, dans les mêmes groupes. Touchez un
groupe pour y entrer, ou tapez pour chercher dans tous ; touchez un son et
l'instrument le joue aussitôt : la liste se ferme et le bouton montre son nom. Le son le garde. Un instrument choisi dans la fenêtre même d'un plugin (un instrument
Kontakt absent de la liste) se choisit toujours là, par **GUI**.

Le même bouton existe pour les deux lecteurs intégrés. Sur un **Lecteur
General MIDI**, il liste les 128 instruments General MIDI par famille (Piano, Organ,
Strings...), les kits de batterie quand le lecteur prend le canal 10, et *Selon les
notes*, qui rend le choix aux changements de programme contenus dans les notes.
Sur un **instrument échantillonné**, il liste les instruments échantillonnés de
l'ordinateur, par type de son, ouvert sur celui qui joue : touchez-en un et il prend
la place de celui qui joue, en gardant le niveau de la ligne, ses effets et sa place dans
le son. Ses contrôles sont ceux du nouvel instrument. Un instrument enregistré
dans plusieurs modes de jeu (*Staccato*, *Sustain*, *Vibrato*) forme un groupe à
lui seul, avec ses modes de jeu à l'intérieur. **Presets...** sur l'ordinateur liste la même chose.

La page ne change que ce qui a changé : choisir un son ou un morceau rallume
le bouton et réécrit le nom là où ils sont, et rien d'autre ne bouge sur la
page.

### L'onglet Mixage

L'onglet **Mixage** est la [table de mixage](#la-table-de-mixage) de
l'ordinateur sur le pupitre, avec ses tranches côte à côte. Faites-la glisser de
côté pour voir le reste. Chacune de vos **Entrées** a, de haut en bas, le son
qu'elle joue (touchez-le pour avoir les instruments de ce son à côté de l'entrée,
et le **Niveau d'entrée** d'une entrée audio), ses **EFFETS D'ENTRÉE** et ses
**EFFETS DU SON**, à activer et couper d'un toucher, ses boutons **EFFETS
PARTAGÉS**, son **Pan**, le fader, puis **Muet** et **Solo**. Après les entrées
viennent les **Groupes**, le **Clic**, les **Effets partagés** aux couleurs de
leurs boutons (chacun dit quelles entrées l'utilisent et sur quelle sortie il
joue), et les **Sorties**. On ajoute et on ouvre les effets, et on crée les
groupes, à l'ordinateur.

Les faders sont toujours à l'écran. Sur une tablette tenue en hauteur, les
effets sont au-dessus ; quand la place manque, **Effets**, au-dessus des tranches,
les montre à la place des faders, et un
second toucher ramène les faders.

Un fader ou un bouton bouge d'autant que votre doigt, et ne saute jamais jusqu'à
lui. Deux touchers mettent un fader à 0 dB, un effet partagé à zéro et un panoramique
au centre. Le vumètre à côté d'un fader passe à l'orange près du haut et au
rouge quand il va saturer. Ce sont les mêmes niveaux qu'à l'ordinateur : un
mouvement ici est enregistré avec la configuration, et celui d'un instrument
vaut pour la partie quand un morceau avec des parties est en place.

Une tablette à laquelle on n'a pas donné de mix de retour à elle -- celle de la
personne au son -- a en haut une rangée de boutons qui disent de quel mix il
s'agit : **Main**, et un pour chaque mix de retour. Touchez celui de quelqu'un et
les faders sont ses oreilles, à régler pour cette personne ; touchez **Main** pour
revenir. **Par entrée...** sur un effet partagé fait des faders ce que chaque
entrée en reçoit, et **Retour à Main** ramène au mix. La ligne en dessous dit
ce que vous changez. Avec un morceau en place, **Donner à (ce morceau) son
propre mix** garde les faders et les muets du mix principal pour ce morceau, comme
**Mix propre à ce morceau** à l'ordinateur. **Chercher le larsen** guette un
sifflement comme à l'ordinateur : le bouton rouge qui apparaît le coupe, et
chaque coupure faite est listée à côté, à retirer d'un toucher. L'endroit où
l'on entend un solo se choisit à l'ordinateur.

**Vos entrées seulement.** Quand vous êtes plusieurs à jouer, chaque tablette peut ne montrer que
les siennes : touchez le nom de la configuration en haut et, sous **Cette tablette**, cochez
vos entrées. L'onglet Sons et le mixage montrent alors celles-là et rien d'autre,
et le mixage laisse de côté les effets partagés et les sorties, qui sont
à tout le groupe. Si aucune n'est cochée, la tablette montre toutes les entrées. Ce choix est
gardé sur la tablette : chaque tablette peut donc avoir le sien.

**Mon mix.** Quand la configuration a un [mix de retour](#mix-de-retour--à-chacun-son-propre-mix-dans-les-in-ears),
le même endroit propose **Votre mix de retour**. Choisissez le vôtre et l'onglet Mixage s'ouvre
sur **Mon mix** : **Mon niveau**, puis un curseur pour chaque entrée telle que vous l'entendez,
vos propres entrées d'abord, puis la **Piste d'accompagnement** et chaque effet partagé.
Rien ici ne change ce qu'entend le public. La barre de niveau en haut
montre alors votre mix au lieu de la sortie principale.

Un lien peut porter ces deux choix, pour préparer une tablette d'un seul coup : ajoutez
`&mine=Upper,Vocal mic` et `&mix=Ears` (les noms de vos entrées et de votre mix) à
l'adresse qu'ouvre la tablette.

Le groupe d'une entrée audio a un bouton **Accordeur**. Touchez-le et jouez une seule corde :
la note s'affiche en grand, avec un repère qui se place au milieu et devient vert
quand la corde est juste. L'entrée est muette tant que l'accordeur est ouvert :
le public n'entend rien ; **Terminé** ramène le son. Si la tablette
se met en veille ou perd le réseau avec l'accordeur ouvert, StageRig ferme
l'accordeur de lui-même au bout de quelques secondes : l'entrée ne reste donc jamais muette.

### Afficher la fenêtre d'un plugin

**GUI**, à droite de l'en-tête de chaque entrée, ouvre la fenêtre du plugin du son en
cours sur la tablette, recopiée depuis l'ordinateur. Il est à la hauteur du
nom du son : pas besoin de faire défiler. Si le son est un split ou une superposition
de plusieurs instruments, **GUI** demande lequel vous vouliez. Les sons
sans plugin n'ont pas de bouton du tout.

![Le Hammond B-3X d'IK Multimedia recopié sur la tablette : les vraies tirettes, la Leslie et le vibrato, dessinés par le plugin lui-même](images/tablet-plugin-gui.png)

C'est le plugin lui-même, et non un dessin de celui-ci : tirez ces tirettes, faites passer la
Leslie de lent à rapide, ouvrez un menu, chargez un autre patch. Ce que vous voyez est
la fenêtre même du plugin : ce qu'elle montre est donc toujours vrai, et il n'y a rien
à préparer pour chaque plugin.

Si la page est ouverte dans un navigateur sur l'ordinateur lui-même, il n'y a rien à
recopier : **GUI** affiche la vraie fenêtre du plugin sur cet écran, au-dessus du
navigateur, et n'ouvre pas d'onglet. Fermez la fenêtre quand vous avez fini.

Il faut pour cela que `x11vnc`, `websockify`, `xdotool` et `novnc` soient installés ; StageRig
le dit s'il en manque. Fonctionne sur les bureaux X11 et Wayland. Si la tablette
montre un rectangle noir, installez `xwayland` et reconnectez-vous à votre session. Rien de plus à
ouvrir dans un pare-feu.

L'onglet porte le nom du son : plusieurs fenêtres de plugin ouvertes se distinguent donc
d'un coup d'œil, et appuyer de nouveau sur **GUI** pour le même instrument ramène au premier plan
son onglet existant au lieu d'en ouvrir un autre.

Un toucher appuie et maintient aussi longtemps que votre doigt : une touche du
clavier dessiné dans le plugin sonne tant que vous la tenez, et une tirette ou un bouton se fait glisser.
Un seul doigt à la fois, cependant : pour le plugin, la recopie est une
souris, et un deuxième doigt est ignoré. Les accords viennent du clavier.

**+** et **-** zooment d'un cran à la fois, et **Ajuster à l'écran** met toute la
fenêtre à l'échelle de l'écran (le bouton indique alors **Taille réelle**). **Déplacer la vue**
confie les touchers au navigateur pour que vous puissiez pincer et faire glisser le plugin ;
appuyez de nouveau dessus (**Fin du déplacement**) pour jouer. **Plein écran** masque la barre
d'adresse du navigateur, et **Quitter le plein écran** la ramène. Les iPhone et les iPad ne proposent pas cela ; sur ceux-ci,
ajoutez StageRig à l'écran d'accueil (plus bas) et ouvrez les fenêtres de plugin de là.

**La fenêtre du plugin doit être dégagée sur l'ordinateur.** Les touchers de la tablette
arrivent sur l'écran de l'ordinateur comme de vrais clics de souris, et un clic va à
la fenêtre qui se trouve au-dessus à cet endroit. StageRig amène la fenêtre du plugin
au premier plan quand vous appuyez sur **GUI** et la garde au-dessus des autres
tant qu'une tablette la regarde. Si les clics semblent malgré tout tomber ailleurs,
c'est que quelque chose la recouvre quand même : écartez-le.

La fenêtre du plugin est protégée par le même code que le reste : elle s'ouvre par
le bouton **GUI** d'une tablette qui a le code, et pour personne d'autre sur
le réseau.

Elle sert à préparer et à régler plutôt qu'à jouer : c'est une fenêtre faite pour une
souris, attendez-vous donc à devoir toucher avec précision et à manquer parfois votre cible.

### Signets : la table de mixage à portée de doigt

Un signet est une page web qu'une tablette ouvre d'un toucher, sans quitter StageRig.
Le plus courant est la table de mixage : avec une table numérique que l'on commande depuis un navigateur,
chaque membre du groupe peut monter son propre mix de retour en plein morceau et retrouver sa
partition l'instant d'après.

Chaque signet est un bouton à côté du nom de la configuration, en haut de la page de la tablette
et de sa page de partition. Un toucher affiche la page par-dessus StageRig, avec une barre
au-dessus : **◀ StageRig** fait revenir, tout comme le geste de retour de la
tablette. StageRig continue dessous : vous retrouvez donc le même morceau et
le même endroit de la partition. La page reste chargée pendant qu'elle est masquée, si bien qu'une
table de mixage n'a pas à se reconnecter à chaque fois.

**En ajouter un.** Sur la tablette, touchez le nom de la configuration et remplissez **Signets**
en bas : un nom, par exemple *Mes in-ears*, et l'adresse de la page, telle que le
navigateur la montre quand vous ouvrez la table de mixage, par exemple `http://10.10.1.1`. Touchez un
signet de la liste pour le modifier ; la flèche l'avance dans l'ordre. Sur
l'ordinateur, ils sont sous **Signets** dans la fenêtre Tablettes (**Tablette** dans
la barre d'outils), et l'on peut les y créer avant même d'activer le contrôle par tablette : chacun est
gardé dès que vous quittez le champ où vous l'avez tapé.

Les signets sont enregistrés avec la configuration : toutes les tablettes du groupe les ont donc.
On ne peut les modifier depuis une tablette que si **Autoriser les modifications depuis la
tablette** est activé.

**Une page qui reste blanche.** Quelques pages web refusent d'être affichées à l'intérieur
d'une autre. Pour celles-là, cochez **S'ouvre dans son propre onglet** : le bouton
ouvre alors la page dans un nouvel onglet du navigateur, et vous revenez en changeant d'onglet.
**Ouvrir dans un onglet**, dans la barre au-dessus d'une page, fait la même chose pour une fois.

Pour essayer les signets sans table de mixage, la démo en ligne de Soundcraft pour la page de la Ui24R
convient : `https://www.soundcraft.com/ui24-software-demo/mixer.html`. Le
**?** à côté de **Signets** dans la fenêtre Tablettes les explique en bref.

La tablette doit pouvoir joindre la page aussi bien que StageRig : une table de mixage sur un réseau
à elle est hors de portée d'une tablette qui est sur un autre. Mettez la table de mixage, l'ordinateur
et les tablettes sur le même réseau.

### Si la tablette n'arrive pas à se connecter

La cause la plus fréquente est un pare-feu sur l'ordinateur. Le symptôme est
déroutant, car le navigateur du portable lui-même ouvre l'adresse sans aucun problème
alors que la tablette attend en vain : seul le trafic venant des autres machines est bloqué.
StageRig vous en avertit quand il peut le détecter. Pour autoriser le port depuis vos
propres réseaux seulement, et non depuis Internet :

```
sudo ufw allow from 192.168.0.0/16 to any port 7777 proto tcp
sudo ufw allow from 10.0.0.0/8 to any port 7777 proto tcp
sudo ufw allow from 172.16.0.0/12 to any port 7777 proto tcp
```

Ces trois plages couvrent votre wifi à la maison, le réseau d'une salle et le point d'accès
de StageRig. Avec un autre pare-feu, le principe est le même : ouvrez le port TCP 7777
aux réseaux privés.

### Quand la salle n'a pas de wifi utilisable

Les réseaux pour invités empêchent souvent les appareils de se voir entre eux, et bien des scènes
n'ont pas de wifi du tout. **Créer un réseau wifi**, dans la fenêtre Tablettes, fait que cet
ordinateur fournit son propre réseau : la tablette rejoint alors directement le portable
et n'a besoin de rien de la part de la salle.

![Fournir notre propre réseau wifi](images/tablet-control-hotspot.png)

Sur un ordinateur qui a deux adaptateurs wifi ou plus, StageRig demande la première fois lequel
utiliser, ainsi que le nom et le mot de passe du réseau ; choisissez-en que vous réutiliserez
volontiers. Avec un seul adaptateur, rien n'est demandé : le réseau s'appelle *StageRig*
et StageRig invente un mot de passe. Dans les deux cas, la fenêtre Tablettes et la ligne
d'état montrent le nom du réseau et son mot de passe, qui restent ensuite
les mêmes : la tablette se reconnecte donc toute seule au concert suivant. La tablette le
rejoint comme n'importe quel wifi, et garde l'accès à Internet par ce à quoi cet ordinateur
est connecté.

Un ordinateur qui n'a qu'un adaptateur wifi quitte son réseau actuel tant que le point d'accès
fonctionne, ce qui est normalement ce que vous voulez sur scène. Un adaptateur wifi USB bon marché vous
donne une deuxième radio pour garder les deux ; la liste des adaptateurs indique lequel est lequel. **Arrêter
le réseau wifi**, dans la même fenêtre, ramène cet ordinateur à son réseau
habituel.

### L'ajouter à l'écran d'accueil

Sur Android, utilisez **Ajouter à l'écran d'accueil** dans le menu de Chrome ; sur un iPhone ou un
iPad, **Partager** puis **Sur l'écran d'accueil** dans Safari. La page s'ouvre alors
en plein écran avec sa propre icône, comme une application, ce qui vaut la peine rien que pour la place
gagnée : une barre d'adresse coûte un cinquième de la hauteur sur un petit écran, et
les fenêtres de plugin la veulent toute. Les navigateurs ne proposent d'eux-mêmes d'installer une page
que sur une adresse `https`, et StageRig utilise du simple `http` sur votre propre
réseau : c'est donc par le menu qu'il faut passer.

## Tempo

Les plugins qui ont un delay, un trémolo ou un arpégiateur calé sur le tempo demandent à StageRig
quel est le tempo. La barre d'outils l'affiche, et **Tap** le règle : tapez quatre fois en
rythme et il suit. Un seul tempo sert à toute l'installation, parce que c'est un groupe qui joue un
morceau à un tempo, et non un instrument, et il est enregistré avec la
configuration. Un morceau peut porter son tempo : charger le morceau le règle alors.

Quand vous connaissez déjà le tempo, tapez-le : cliquez sur le nombre à côté de **Tap** et il
devient un champ de texte. Tapez, appuyez sur Entrée, et voilà le tempo ; Échap le laisse
tel quel. Tout ce qui sort de la plage de 20 à 300 est ramené à la limite la plus proche plutôt que
refusé, et les décimales sont gardées : 97,5 reste 97,5.

Une pédale ou un bouton peut le taper ; cela s'apprend là où s'apprennent toutes les pédales : **Pédales et
boutons ▸ Taper le tempo ▸ Apprendre**, puis appuyez dessus -- c'est plus simple que de chercher ce
qu'envoie votre clavier, et cela marche même si quelque chose y est déjà assigné.
Un clic droit sur **Tap** est le raccourci pour y arriver ; il montre aussi la pédale déjà
assignée, et **Taper un numéro de contrôleur...** pour une pédale que vous n'avez pas sous la main.

Une pédale interrupteur est le choix habituel ; la plupart envoient le CC 64 ou le CC 80.
Ce contrôleur marche sur n'importe quelle entrée et dans n'importe quel son : il tape donc le tempo
quoi que vous soyez en train de jouer, et seul l'appui compte, pas le relâchement.

La tablette montre le tempo et **TAP TEMPO** dans son en-tête : vous pouvez donc le régler
depuis le pupitre. Taper sur la tablette est aussi précis que sur le portable.

Des tapes espacées de plus de deux secondes font repartir le compte à zéro : vous pouvez donc vous arrêter, réfléchir
et recommencer. Seules les huit dernières tapes comptent : une accélération est donc suivie
au lieu d'être noyée dans la moyenne.

Quand aucune piste d'accompagnement ne joue, StageRig dit aux plugins que la musique tourne en permanence,
depuis la première mesure, au tempo du moment. Quand une piste d'accompagnement démarre, la position
saute à sa première mesure et la suit. Si le delay d'un plugin ne se cale toujours pas,
c'est peut-être qu'il ne demande jamais le tempo à l'hôte ; réglez-le dans le plugin.

### Mettre un passage en boucle

**Boucle**, à côté de Pédales..., met en boucle ce que vous jouez sur le clavier choisi : appuyez dessus
et jouez ; appuyez de nouveau et le passage tourne tout seul, ajusté à un nombre
entier de mesures au tempo de l'installation (le plus proche ; au moins une), pendant que vous jouez
par-dessus. Appuyez encore pour l'arrêter, encore pour le reprendre du début ; un clic droit
donne **Arrêter la boucle** et **Effacer la boucle**. Le bouton indique *Enr...*, puis *2 mesures*, puis *Boucle >*.

Une pédale est le moyen de le faire en gardant les mains sur les touches : **Pédales...
▸ Enregistrer, lire, arrêter**, et une deuxième pédale pour **Effacer la boucle**. La
pédale met en boucle le clavier sur lequel elle est branchée. Appuyez sur le *un* : la boucle
commence à l'instant où vous appuyez, et finit sur la barre de mesure la plus proche de votre deuxième
appui ; un passage d'une mesure joué un peu trop long ou trop court retombe donc quand même
en place. La boucle joue dans le son où se trouve le clavier, quel qu'il soit : un
changement de programme change donc le sien.

### Enregistrer le concert

**Options ▸ Le concert ▸ Enregistrer le concert** écrit chaque sortie dans son propre fichier WAV --
*Main.wav*, *In-ears.wav* -- exactement telle qu'elle est partie vers la table, après les
effets master et le volume, et tout ce que les claviers ont envoyé dans
*keyboards.mid*, une piste par entrée, calée sur l'horloge. La barre d'état indique
**ENR** avec le temps ; **Options ▸ Le concert ▸ Arrêter l'enregistrement du concert** termine les fichiers. Une
prise est un dossier nommé d'après la date et l'heure dans `MySetup.stagerig.recordings/`,
à côté de la configuration : elle voyage donc avec elle, comme les partitions. Réécoutez une
répétition, ou gardez la soirée qui s'est bien passée.

Quand **Enregistrer aussi chaque entrée** est coché dans le mixage, une prise contient aussi un fichier
pour chaque entrée -- *Input - Vocals.wav*, *Input - Guitar.wav* -- telle qu'elle sonnait
après ses propres effets et avant son fader dans le mixage : un multipiste de la
soirée, à remixer chez vous. Cela prend effet au prochain enregistrement lancé.

### Ableton Link

**Options ▸ Audio et synchro ▸ Ableton Link** partage le tempo et les temps par le réseau
avec tout ce qui a Link : Live ou Bitwig sur un autre portable, une application de
boucles sur un téléphone, le logiciel d'un DJ, une boîte à rythmes qui le parle. Rien à
connecter : ils se trouvent les uns les autres sur le wifi (le point d'accès de StageRig convient
aussi), et l'affichage du tempo montre *Link · 2* pour deux autres. Dès lors,
le tempo de l'installation et le leur ne sont qu'un seul nombre, celui du dernier côté qui l'a réglé :
tapez le vôtre et ils suivent ; laissez la batterie taper le sien et votre clic,
vos arpégiateurs, vos delays et votre horloge MIDI suivent. **Lecture** sur la piste d'accompagnement
attend la prochaine barre de mesure commune, décompte compris : sa première mesure est donc
celle du groupe. **Link démarre et arrête aussi les autres** fait agir Lecture et Arrêter
dans les deux sens ; désactivé, chaque côté garde ses propres commandes de lecture. Dans une salle dont le réseau
isole les appareils, vous verrez *Link* sans nombre, et rien d'autre ne change.

Link vient d'Ableton, il est open source et il est intégré -- voir *Licence* dans le
README.

### Contrôle OSC

**Options ▸ Audio et synchro ▸ OSC** permet à tout ce qui parle OSC (Open Sound
Control) de commander l'installation par le réseau : TouchOSC ou Open Stage Control sur une
tablette, un pupitre lumière, un contrôleur de spectacle, un script. Cochez **Recevoir des ordres par
OSC**, puis **Ports et adresses...** montre où envoyer : l'adresse de cet ordinateur
et le port sur lequel StageRig écoute (9000 sauf si vous le changez). Mettez
les deux dans le contrôleur.

Pour que le contrôleur montre ce qui joue, tapez sa propre adresse dans
**Envoyer ce qui joue à**, ainsi que le port sur lequel il écoute (9001 sauf si vous le
changez). StageRig lui dit alors le morceau, la partie, le son de chaque entrée,
le tempo et si la piste d'accompagnement joue, chaque fois que l'un d'eux change.

Les numéros sont ceux que montre StageRig : les morceaux, les set lists, les parties et les entrées se comptent
à partir de 1, les sons à partir de 000. On peut mettre un nom à la place d'un numéro, en majuscules ou en minuscules :
`/stagerig/song "Let It Be"`, `/stagerig/sound Upper 12`. Un bouton qui envoie 1
quand on l'enfonce et 0 quand on le lâche n'agit qu'à l'appui. Les faders peuvent envoyer
de 0 à 1 ou, comme en MIDI, de 0 à 127 ; les deux sont compris.

| Adresse | Ce qu'elle fait |
| --- | --- |
| `/stagerig/song <number or name>` | Un morceau, d'après sa place dans la liste des morceaux |
| `/stagerig/song/next`, `/song/previous` | Le morceau suivant ou précédent de la set list |
| `/stagerig/set <number or name>` | Une set list |
| `/stagerig/set/song <number>` | Un morceau d'après sa place dans la set list |
| `/stagerig/part <number or name>` | Une partie du morceau en cours |
| `/stagerig/part/next`, `/part/previous` | La partie suivante ou précédente |
| `/stagerig/sound <input> <number or name>` | Un son sur une entrée |
| `/stagerig/knob <input> <knob> <value>` | Un bouton ou un interrupteur du panneau propre au son (*Boutons à l'écran*), par son nom ou sa place |
| `/stagerig/cc <input> <controller> <value>` | Un contrôleur dans une entrée, comme si son clavier l'avait envoyé : toutes les assignations MIDI marchent ainsi depuis OSC |
| `/stagerig/note <input> <note> <velocity>` | Une note dans une entrée ; la vélocité 0 la relâche |
| `/stagerig/play`, `/stop`, `/playstop` | La piste d'accompagnement |
| `/stagerig/tempo <bpm>`, `/stagerig/tap` | Le tempo, ou une tape de celui-ci |
| `/stagerig/transpose <semitones>` | La transposition de la soirée |
| `/stagerig/panic` | Toutes les notes arrêtées, ainsi que la piste d'accompagnement |
| `/stagerig/refresh` | Tout ce qui suit, envoyé de nouveau |

Renvoyés : `/stagerig/song/number`, `/song/name`, `/part/number`, `/part/name`,
`/tempo`, `/playing`, `/transpose`, et pour chaque entrée *n*
`/stagerig/input/n/name`, `/input/n/sound` et `/input/n/sound/name`.

**Un exemple : Open Stage Control.** Avec StageRig sur le port 9000 et Open Stage
Control sur le même ordinateur :

1. Dans le lanceur d'Open Stage Control, réglez **send** sur `127.0.0.1:9000` et
   **osc-port** sur `9001`, puis démarrez-le. (Depuis un autre ordinateur, mettez
   l'adresse de StageRig à la place de `127.0.0.1`.)
2. Dans **Ports et adresses...** de StageRig, tapez `127.0.0.1` dans **Envoyer ce
   qui joue à** (ou l'adresse de l'autre ordinateur), port 9001.
3. Dans l'éditeur d'Open Stage Control, ajoutez un **button**, réglez son **address** sur
   `/stagerig/part/next` et son **mode** sur `tap`. Appuyez dessus : la partie suivante
   arrive.
4. Ajoutez un widget **text** avec l'adresse `/stagerig/part/name` : il montre le
   nom de la partie chaque fois qu'il change. Un bouton sur `/stagerig/refresh` remplit
   d'un coup tous les widgets de ce genre, après l'ouverture d'une disposition.

Une disposition pour commencer, avec affichage du morceau, de la partie et du tempo, et des
boutons pour les morceaux, les parties, la piste d'accompagnement, le tap tempo et la panique, se
trouve dans le dépôt de StageRig :
[docs/examples/open-stage-control/stagerig.json](https://github.com/dguedry/stagerig/blob/main/docs/examples/open-stage-control/stagerig.json).
Téléchargez-la et ouvrez-la avec **Session ▸ Open**. Chacun de ses widgets envoie à
`127.0.0.1:9000` : si StageRig est sur un autre ordinateur, changez leur **target**.

Un bouton pour un morceau a l'adresse `/stagerig/song`, et le numéro ou le nom du
morceau dans **preArgs**. Un fader pour un bouton rotatif a l'adresse `/stagerig/knob`,
l'entrée et le bouton dans **preArgs** (`["Upper", "Brightness"]`) et une plage
de 0 à 1. TouchOSC se règle de la même façon : l'adresse de StageRig et le port 9000
comme hôte, sa propre adresse et son propre port dans StageRig pour ce qui revient.

OSC n'a pas de mot de passe : toute personne du même réseau qui connaît le port peut envoyer.
Sur le wifi partagé d'une salle, laissez-le désactivé, ou utilisez le point d'accès de StageRig.

### Suivre une horloge MIDI

Quand une boîte à rythmes, un séquenceur ou un looper donne le tempo au groupe, l'installation
peut prendre le sien sur lui. **Options ▸ Audio et synchro ▸ Suivre une horloge
MIDI** liste les appareils MIDI de l'ordinateur ; cochez celui à suivre. Un seul
au plus : en cocher un autre déplace la coche, et cocher de nouveau le même
cesse de le suivre.

Tant que l'horloge de cet appareil tourne, le tempo de l'installation est celui de l'horloge, et
tout ce qui dépend du tempo suit : les delays et les arpégiateurs synchronisés des
plugins, le looper, l'horloge envoyée aux autres machines. L'affichage du
tempo indique **Horloge** à côté du nombre. Changez le tempo de l'appareil et
l'installation suit en un demi-temps environ. Un tempo tapé ou saisi ici, ou le
tempo propre d'un morceau, ne dure que jusqu'au prochain temps de l'horloge -- l'horloge est le
maître tant qu'elle tourne.

Quand l'horloge s'arrête, l'affichage indique **Pas d'horloge** et l'installation garde le
dernier tempo ; taper et saisir un tempo marchent de nouveau. S'il indique **Pas d'horloge** alors que
l'appareil joue, c'est que l'appareil n'envoie pas son horloge : cherchez *MIDI clock
out* ou *Sync out* dans ses réglages.

**Ses Start et Stop démarrent et arrêtent aussi la piste d'accompagnement** fait ce que son nom
indique, pour un morceau qui a une piste d'accompagnement.

Deux choses à savoir. L'installation suit la *vitesse* de l'appareil, pas ses barres
de mesure : un delay ou un arpégiateur reste au tempo, mais une longue boucle enregistrée
ici n'est pas verrouillée sur la première mesure de l'appareil. (Ableton Link, plus haut, partage aussi
la mesure.) Et un appareil que l'on suit ne doit pas être coché en même temps sous
*Horloge MIDI vers le matériel* s'il retransmet ce qu'il reçoit : l'horloge
tournerait en rond. Ce choix est enregistré avec la configuration, et un appareil
qui a été débranché est suivi de nouveau à son retour.

### Horloge MIDI vers le matériel

*En vidéo :* [Plus d'entrées, pédales, boutons et sortie MIDI](https://youtu.be/2Etb9X7BH9E) montre une boîte à rythmes
qui suit le tempo.

**Options ▸ Audio et synchro ▸ Horloge MIDI vers le matériel** liste les appareils MIDI de l'ordinateur ; cochez-en
un et StageRig lui envoie l'horloge MIDI -- 24 tops par temps au tempo de l'installation --
pour qu'une boîte à rythmes, l'arpégiateur d'un synthé matériel ou une pédale de delay reste en place
avec tout le reste. Un tempo tapé lui parvient aussitôt. Quand la piste
d'accompagnement démarre, l'appareil reçoit **Start** : sa première mesure est donc celle de la piste ; quand
la piste s'arrête, il reçoit **Stop**. On peut cocher plusieurs appareils. Ce choix est enregistré
avec la configuration.

## Imprimer la liste des sons

**Options ▸ Le concert ▸ Imprimer la liste des sons...** écrit une feuille qui dit
quel numéro de programme joue quel son, et l'ouvre dans votre navigateur ; imprimez-la
de là. Seuls les sons que vous avez remplis y figurent, avec pour chacun son
numéro, son nom et les instruments qu'il contient, regroupés par entrée avec l'appareil
MIDI et le canal, et par groupe à l'intérieur de l'entrée. Scotchez-la sur le clavier et
vous n'aurez plus jamais à retenir que le Rhodes est le 001.

Si le contrôle par tablette est actif quand vous imprimez, la feuille porte aussi le code
carré de la fenêtre Tablettes : la page posée sur le clavier sert donc aussi d'accès à
la tablette.

![Le code tel qu'il est imprimé](images/qr-example.png)

## Le clavier à l'écran

**Clavier**, dans la barre d'outils, ouvre un clavier à l'écran en bas de la
fenêtre, avec vélocité, sustain, molette de modulation, pitch bend, et un numéro
et une valeur de contrôleur au choix. Il joue dans l'entrée choisie, sur le canal de cette entrée,
par exactement le même chemin qu'un vrai clavier : il convient donc pour essayer
des sons, vérifier des splits et faire de l'apprentissage MIDI sans contrôleur branché.

Les touches suivent l'instrument sur lequel vous cliquez : **cliquez sur un instrument** du
son et les touches jouent celui-là, sur son canal. Un bouton à côté de *Joue
dans* indique le canal et l'instrument (*c 5 · Upper: Big Strings*) et
liste les autres. C'est ainsi que l'on écoute une seule partie d'un son de Piste d'accompagnement, ou
un seul instrument d'un clavier réglé sur *Tous les canaux* dont le son donne à chaque
canal son propre son. Une entrée qui a son propre canal joue dessus et
ne propose pas de choix.

Cliquez sur les touches à la souris, ou donnez le focus au clavier à l'écran et servez-vous du clavier de
l'ordinateur : `A S D F G H J K` pour les touches blanches, `W E T Y U` pour les dièses, `Z` et `X`
pour changer d'octave.

## Réglages audio et latence

La **taille du tampon** est la quantité d'audio que l'ordinateur prépare à la fois, en
échantillons. Un tampon plus petit, c'est moins de retard entre une touche et le son, et
moins de marge pour un plugin lent ; 128 échantillons font 2,7 ms à 48 kHz et sont une bonne valeur
de départ sur scène. *Choisir une taille de tampon*, plus bas, dit laquelle prendre et que faire
quand le son craque.

**Audio...** a deux parties. Chaque changement y prend effet aussitôt et est
gardé : il n'y a rien à appliquer ni à enregistrer. En haut se trouve la section propre à StageRig, **NIVEAU ET
LATENCE** :

- **Taille du tampon** (JACK seulement) -- le tampon que StageRig demande au système audio
  de l'ordinateur. 128 est la valeur par défaut pour la scène ; 64 si la machine est tranquille et
  dispose de l'ordonnancement temps réel (voir plus bas). Sur ALSA, elle est masquée : StageRig a
  l'interface pour lui seul, et son tampon est **Taille du tampon** dans le choix de l'appareil,
  plus bas.
- **Imposer cette taille de tampon à tout le système tant que StageRig tourne** (JACK
  seulement) -- activé par défaut. Maintient tout le système audio à cette taille de tampon et
  à 48 kHz tant que StageRig tourne, y compris le son de tous les autres programmes, et
  remet les valeurs d'avant quand vous quittez ou dès que vous le décochez. Sans
  cela, une autre application peut imposer un grand tampon, et StageRig ne peut pas en obtenir un petit.
- **Garder le processeur à pleine vitesse tant que StageRig tourne** -- activé par défaut.
  Maintient l'ordinateur dans son mode d'alimentation hautes performances, pour que le processeur ne
  ralentisse pas entre les notes et ne réponde pas en retard, cause fréquente de craquements. Garde
  aussi le processeur hors du sommeil profond entre les tampons, ce qui consomme un peu plus : sur un
  portable, jouez branché sur le secteur. L'ordinateur
  revient à son mode habituel quand StageRig se ferme ou plante. Nécessite
  le service power-profiles du système, présent dans Ubuntu, Mint et Fedora.
  Le décocher demande d'abord confirmation. Tant qu'il est désactivé, la barre d'état affiche
  *mode performance désactivé* en orange, la vérification d'avant-concert le signale comme un problème,
  et le journal le note à chaque démarrage.
- **Volume Linux** (JACK seulement) -- le volume de Linux lui-même pour l'interface choisie : le même
  réglage que le curseur de volume du bureau pour cet appareil. Il s'applique après
  les niveaux de StageRig, à tous les programmes qui jouent sur cette interface : ce n'est donc pas
  le niveau de sortie de StageRig (celui-là est dans **Options ▸ Audio et synchro ▸ Sorties et
  effets master...**). Un appareil USB que l'on vient de brancher démarre souvent bien en dessous
  du maximum, ce qui rend tout trop faible. **100%** laisse passer StageRig
  tel quel, ce qui est le mieux sur scène : réglez le volume avec StageRig et votre
  ampli. Baissez vos enceintes avant d'appuyer dessus, car le saut peut être
  important. Une interface sans volume Linux à elle le signale. Sur ALSA, la ligne n'est
  pas affichée.

  StageRig ne le change jamais de lui-même. La première fois qu'il joue dans une
  interface que Linux tient en dessous de 100 %, il pose la question une fois : **Le déplacer dans StageRig**
  baisse les sorties de StageRig exactement de ce que Linux retirait (28 % fait environ
  33 dB), puis met le volume Linux à 100 % : l'installation sonne donc exactement aussi
  fort qu'avant et son niveau se trouve là où vous irez le chercher. Les autres programmes
  sur cette interface deviennent plus forts. **Annuler** n'y touche pas, et StageRig ne pose plus
  la question pour cette interface.
- Une ligne d'état montre l'appareil, la taille de tampon réellement obtenue, la
  latence qui en résulte, si l'ordonnancement temps réel est disponible, et les avertissements.

La partie du bas est le choix de l'appareil : type d'appareil, appareil et canaux de
sortie, fréquence d'échantillonnage et, pour les entrées audio, l'appareil d'entrée et ceux de ses
canaux à ouvrir. Seuls les canaux ouverts sont proposés à une entrée audio. Avec le
type ALSA, seules les cartes son sont proposées comme entrées : l'entrée par défaut du système et
celles des serveurs de son sont écartées, car les lire peut provoquer un plantage.

**Un appareil audio éteint puis rallumé** -- un clavier avec son propre audio
USB, une interface qui perd son alimentation -- est reconnecté tout seul, avec le type
ALSA comme avec le type JACK, en général dans les quelques secondes qui suivent son retour ;
la barre d'état dit quand il disparaît et quand il est revenu, et le choix fait dans
**Audio...** est gardé entre-temps. Il en va de même après un redémarrage du système
audio de l'ordinateur.

**Rouvrir l'audio**, tout en bas, ferme et rouvre l'appareil audio. Utilisez-le
quand le son s'est arrêté, par exemple après un redémarrage du système audio de l'ordinateur
ou le retour d'un appareil audio.

### Choisir une taille de tampon

Une seule taille de tampon compte, et l'endroit où elle se règle dépend du
type d'appareil :

| Type d'appareil | Le tampon qui compte | Où |
|---|---|---|
| **ALSA** (StageRig a l'interface pour lui seul) | **Taille du tampon** | Le choix de l'appareil, partie basse de **Audio...** |
| **JACK** (par le système audio de l'ordinateur) | **Taille du tampon** | **NIVEAU ET LATENCE**, en haut de **Audio...** |

Sur ALSA, celle du haut est masquée : seule celle qui compte est donc affichée.

| Tampon | Un tampon à 48 kHz | À utiliser quand |
|---|---|---|
| 64 | 1,3 ms | Une machine tranquille avec des plugins légers, et vous voulez le toucher le plus direct. |
| **128** | 2,7 ms | Le point de départ. |
| **256** | 5,3 ms | Le moindre craquement à 128 : le choix sûr pour une interface USB, et pour les grosses bibliothèques d'échantillons. |
| 512 | 10,7 ms | Des sons lourds sur une machine lente. Le retard commence à se sentir sous les doigts. |

Le retard que vous sentez dépasse un tampon : l'interface en garde quelques-uns
en réserve, et son électronique en ajoute un peu. La ligne d'état en haut de
**Audio...** montre le chiffre réel pour l'appareil tel qu'il tourne (*latence de
sortie*), et c'est à celui-là qu'il faut se fier. Sur ALSA, on peut aussi choisir n'importe quelle taille
intermédiaire (192, 224) ; les valeurs rondes ci-dessus sont celles à essayer d'abord.

**Comment choisir.** Partez de 128 et jouez votre son le plus lourd, énergiquement, pendant
quelques minutes, en surveillant la barre d'état en bas de la fenêtre principale :

- Rien n'apparaît : restez-y, ou essayez 64.
- ***N coupures*** apparaît et augmente : un plugin ne répond pas dans le temps
  d'un tampon. Montez d'un cran (de 128 à 256), ou allégez ce son.
- ***N sous-alimentations*** apparaît et augmente : c'est l'interface elle-même qui s'est trouvée à sec --
  l'ordinateur ne lui a pas fourni le tampon suivant à temps. Montez d'un cran ; si cela
  continue à 256, voyez *Quand le son craque* plus bas.

Quelques coupures pendant le chargement d'un son sont normales et ne s'entendent pas.
Les deux compteurs repartent de zéro à chaque démarrage de StageRig, et chaque sous-alimentation est
notée dans le journal avec l'heure et la taille du tampon, à consulter après un
concert. Les coupures y sont notées aussi, avec le nom du plugin qui a
répondu en retard.

### Quand le son craque

Sur un ordinateur rapide, les craquements ne viennent presque jamais d'un ordinateur trop lent. Voici, dans
l'ordre, ce qui les provoque :

1. **Le tampon est trop petit pour ce son.** Un cran de plus, comme ci-dessus.
2. **L'audio ne tourne pas en priorité temps réel.** Il faut laisser le son
   passer avant tout le reste sur l'ordinateur, sinon un moment chargé n'importe où
   -- une page web, une copie de fichier -- le retarde. StageRig le demande
   de lui-même, pour son propre audio et pour celui de chaque plugin, à chaque démarrage de l'appareil
   audio, et il fait passer le traitement qui produit le son de chaque plugin Windows
   avant le travail de fond de ce plugin (lecture sur le disque, analyse de sa
   bibliothèque). Il ne lui faut de votre part qu'une autorisation : la ligne d'état dans
   **Audio...** indique *ordonnancement temps réel disponible*, et avertit en orange dans le cas
   contraire. Si elle avertit, lancez `ulimit -r` ; si la réponse est 0, ajoutez-vous au
   groupe `pipewire` avec `sudo usermod -aG pipewire $USER`, puis fermez votre session et
   rouvrez-la.
3. **Une entrée sur un autre appareil que la sortie.** Deux appareils, ce sont deux
   horloges ; voyez *Un seul appareil pour l'entrée et la sortie* plus bas. Ne choisissez aucune entrée si
   vous n'en utilisez pas.
4. **Le processeur qui ralentit entre les notes.** Laissez **Garder le processeur
   à pleine vitesse tant que StageRig tourne** coché.
5. **Une autre application audio.** Un séquenceur comme Bitwig impose à tout le
   système audio sa propre taille de tampon toutes les quelques secondes ; avec le type JACK,
   StageRig affiche alors *horloge tenue par une autre application* dans la barre d'état et
   ne peut pas obtenir la sienne. Fermez-la, ou utilisez le type ALSA, que les autres sons
   ne peuvent pas atteindre.
6. **Deux appareils audio USB sur un même groupe de prises.** Les appareils audio anciens (USB 1.1),
   dont l'audio intégré d'un clavier, se partagent une petite capacité par
   groupe de prises ; voyez *... n'a pas de place sur sa connexion USB* sous
   *Quand quelque chose lâche sur scène*.

Pour un ordinateur qui sert surtout à jouer, une dernière étape vaut la peine d'être faite une fois :
démarrer Linux avec son ordonnancement à faible latence activé. Ajoutez `preempt=full threadirqs`
aux options de démarrage du noyau (sur Ubuntu et Mint : la ligne `GRUB_CMDLINE_LINUX_DEFAULT`
dans `/etc/default/grub`, puis `sudo update-grub` et redémarrez). Rien
d'autre ne change, et retirer ces mots annule le tout. Un noyau
« temps réel » séparé est rarement nécessaire en plus de cela, et peut mal s'entendre avec
le pilote graphique de NVIDIA.

### Quel appareil, et quel type d'appareil

**Un seul appareil pour l'entrée et la sortie.** Une entrée sur un autre appareil que la
sortie est une deuxième horloge qu'il faut garder au pas, et un appareil USB,
surtout l'audio intégré d'un clavier, craque à le faire avec de petits tampons. La
ligne d'état vous en avertit : utilisez une seule interface pour les deux, ou ne choisissez aucune entrée si
aucune entrée audio ne sert.

**Une interface USB avec le type ALSA** est pilotée directement par StageRig. Un tampon
de moins de 128 échantillons y sonne comme un câble cassé (256 est sûr, 128 marche
souvent), et la ligne d'état vous en avertit. L'audio USB intégré d'un clavier
est le moins tolérant de tous : commencez à 256.

**JACK ou ALSA ?** Commencez par **JACK**. Il passe par le
système audio de l'ordinateur (PipeWire), qui garde peu de son en attente
et partage l'interface avec les autres applications. **ALSA** donne à StageRig
l'interface pour lui seul, sans rien entre les deux : il y a donc moins de choses qui peuvent mal
tourner. La quantité de son gardée en attente dépend de l'entrée. Avec une entrée
choisie sur la même interface que la sortie, c'est deux tampons (trois au-dessous de 128
échantillons), et le retard ne bouge pas de plus d'une milliseconde de la soirée : sur l'interface que nous avons mesurée,
d'un micro aux enceintes, 17 ms avec un tampon de 256 et 12 ms avec 128, un peu
moins que par JACK. Sans entrée choisie, c'est quatre tampons, environ 10 ms de
plus à 256. Utilisez ALSA pour des micros qui demandent le moins de retard, ou quand
c'est le système audio lui-même qui pose problème. Sur ALSA, la liste montre chaque interface une seule fois, sous
un nom simple (le SL73 est **SL — USB Audio**), et l'ouvre toujours directement ;
le son HDMI des écrans et les prises numériques S/PDIF sont écartés, et une interface
USB vient en premier. Quand vous passez à ALSA, l'entrée est d'abord sur aucune :
choisissez-en une sur la même interface que la sortie, si elle en a une : le retard
est plus court, même si rien n'y est branché. StageRig demande l'interface au système audio du bureau, qui
la libère : les autres applications ne peuvent pas jouer par elle tant que StageRig tourne, et elle est
rendue quand vous passez à JACK ou que vous quittez. Dans les deux cas, un appareil
éteint puis rallumé est reconnecté, et un choix enregistré sous l'un des anciens noms d'ALSA
est transféré de lui-même vers le nouveau.

## Enregistrer votre configuration

Une configuration est un seul fichier `.stagerig.json` qui contient toutes les
entrées, tous les sons, plugins et assignations, y compris l'état propre à
chaque plugin, ainsi que vos morceaux et vos set lists.

- **Enregistrer** / **Enregistrer sous...** écrivent le fichier. Le dernier
  fichier se rouvre au démarrage suivant. Les nouveaux enregistrements
  utilisent `.stagerig.json` ; un `.performer.json` d'avant le changement de
  nom s'ouvre comme avant et garde son nom.
- L'état d'un plugin est relevé chaque fois que vous quittez un son, fermez la
  fenêtre d'un plugin, déchargez un son ou enregistrez : les retouches faites
  dans la fenêtre du plugin sont donc conservées.
- StageRig enregistre automatiquement environ une minute après un changement,
  et quand vous quittez. Si un fichier de configuration est ouvert,
  l'enregistrement automatique écrit dans ce fichier même (l'enregistrement
  précédent est gardé sous `<name>.bak`) : fermer StageRig ne fait donc jamais
  perdre les dernières minutes -- et on ne peut pas quitter sans enregistrer :
  pour garder une configuration telle qu'elle était, faites **Enregistrer
  sous...** avec un nouveau nom avant de la modifier. Une configuration jamais
  enregistrée, ou faite par un StageRig plus récent, va plutôt dans
  `~/.config/StageRig/autosave.stagerig.json`. Si l'enregistrement automatique
  est plus récent que la configuration que vous ouvrez, la barre d'état le
  signale.
- Un plugin peut se taire un instant pendant qu'on lui demande ses réglages :
  l'enregistrement automatique ne les demande donc que lorsque rien n'a joué
  depuis deux secondes : aucune touche ni pédale enfoncée, aucun son d'un
  clavier, aucune piste d'accompagnement. D'ici là, il enregistre tout le
  reste. Les entrées avec un micro ou une guitare ne le retiennent pas.
  **Enregistrer** n'attend pas : appuyez dessus entre les morceaux, pas en
  plein morceau.

- Chaque enregistrement garde le précédent à côté du fichier, sous
  `<name>.bak`. Une configuration illisible (une coupure de courant ou un
  disque plein peut tronquer un fichier) est chargée à partir de cette copie,
  et une fenêtre le dit. Si aucun des deux ne se lit, StageRig démarre vide, le
  dit, et met de côté l'enregistrement automatique présent sur le disque avant
  d'en écrire un nouveau : rien n'est supprimé.
- Les versions antérieures d'une configuration sont gardées aussi, dans un
  dossier à côté qui porte le nom du fichier suivi de `.history` : une copie
  datée, au plus toutes les demi-heures où elle est enregistrée, les trente
  dernières, ou moins si elles dépassent 500 Mo. Pour revenir à l'une d'elles,
  fermez StageRig, copiez-la par-dessus la configuration, sous le nom de
  celle-ci, puis relancez StageRig.

Un fichier de configuration est du texte brut : une copie suffit comme
sauvegarde.

## Jouer en concert

**Options ▸ Le concert ▸ Vérification avant concert...** examine tout ce qui
peut se savoir avant le premier morceau et en dresse la liste, le plus grave
d'abord, avec un point rouge pour ce qu'il faut réparer, orange pour ce qui
mérite un coup d'œil, et vert pour ce qui va bien :

- l'interface audio, son tampon, et si l'audio tourne en priorité temps réel ;
- les blocs audio arrivés en retard dans la dernière minute, et la charge de
  l'audio ;
- l'appareil MIDI de chaque clavier, et les appareils qui reçoivent l'horloge
  MIDI ;
- chaque plugin de la configuration : en marche, encore en chargement, en
  échec, ou absent de cet ordinateur -- et combien ne se chargeraient qu'au
  moment d'être choisis si le préchargement est désactivé ;
- tout plugin qui ajoute 3 ms ou plus de retard de son fait (un limiteur qui
  anticipe, un égaliseur à phase linéaire), que vous sentez en plus du tampon ;
- les fichiers d'accompagnement et les partitions des morceaux de la set list ;
- ce qui s'est passé ce soir : les plugins qui ont planté et ont été relancés,
  et le nombre d'interventions de la protection ;
- l'alimentation (un ordinateur portable sur batterie), l'espace disque
  nécessaire à un enregistrement, les modifications non enregistrées, et la
  tablette.

Réparez ce qui est en rouge, appuyez sur **Vérifier à nouveau**, et jouez.
Ensuite, le reste de la liste :

- Laissez **Options ▸ Entrées ▸ Libérer de la mémoire** désactivé et donnez à
  StageRig le temps de tout charger avant le premier morceau. Le compteur d'un
  son dans la liste SONS est orange pendant le chargement et vert quand le son
  est prêt.
- Vérifiez que la barre d'état indique la taille de tampon attendue et aucune
  *coupure* ni *sous-alimentation*.
- Laissez activé **Laisser sonner les notes tenues lors d'un changement de
  programme** et réglez la **Traîne** assez longue pour que les changements de
  programme ne coupent pas la fin de vos notes.
- Apprenez où se trouve **PANIQUE**.
- Gardez dans votre configuration une entrée par clavier, avec des numéros de
  programme qui correspondent aux numéros de patch de votre clavier : vous
  n'aurez jamais à toucher l'ordinateur.

## Quand quelque chose lâche sur scène

StageRig est conçu pour qu'aucune panne isolée n'arrête le son.

- **Un plugin plante.** Chaque plugin tourne dans son propre processus : un
  plantage n'emporte que ce plugin. Il est relancé tout seul, avec son état
  enregistré, sur le son où il était. La barre d'état le nomme
  (*Diva s'est arrêté (...). Redémarrage...*), et rien d'autre ne s'arrête. Il
  est relancé jusqu'à trois fois en une minute ; s'il plante encore après cela,
  il reste éteint au lieu d'être relancé sans fin ; **Recharger** sur sa ligne
  réessaie.
- **Un plugin se bloque.** Un plugin coincé dans son traitement audio ne plante
  jamais ; il devient simplement muet. Après cinq secondes sans audio de sa
  part (vingt tant que sa fenêtre est ouverte), il est arrêté et relancé de la
  même façon.
- **Un plugin envoie n'importe quoi.** Chaque sortie passe par une protection
  avant d'arriver à l'interface. Un échantillon qui n'est pas un nombre devient
  du silence, et tout ce qui dépasse la pleine échelle est aussitôt ramené juste
  en dessous, puis relâché en un dixième de seconde. Sous la pleine échelle, la
  protection ne fait rien : elle ne colore donc jamais le son. Elle est toujours
  active, pour la sono comme pour les in-ears.
- **StageRig lui-même s'arrête.** StageRig tourne sous la garde d'un petit
  processus, le veilleur. Si StageRig meurt -- un plantage, ou le système à
  court de mémoire --, il est relancé aussitôt et revient sur le morceau, la
  partie et les sons où il en était, avec le même tempo. La piste
  d'accompagnement est prête mais pas lancée ; appuyez sur Lecture quand le
  groupe reprend. La barre d'état dit ce qui s'est passé. Quitter, c'est
  quitter : fermer la fenêtre, Ctrl+C ou la fermeture de la session arrêtent les
  deux, et un StageRig qui tombe pendant qu'il quitte reste fermé. Cinq
  plantages en deux minutes, ou cinq lancements de suite qui ont chacun duré
  moins de trois minutes (un plugin qui échoue à chaque chargement), signifient
  que quelque chose ne va pas dans la configuration ou l'ordinateur : le
  veilleur cesse d'essayer, et le dit dans une fenêtre.

- **Un clavier ou une interface MIDI décroche.** Débranché, éteint puis
  rallumé, ou un hoquet USB d'une fraction de seconde : toutes les notes et la
  pédale de sustain qu'il tenait sont relâchées aussitôt, rien ne reste donc
  bloqué. À son retour, il est repris tout seul, par son nom, quel que soit le
  numéro de port que l'ordinateur lui donne cette fois, et ses boutons, écrans
  et lumières reviennent avec lui. Deux claviers du même modèle restent chacun
  sur leur entrée. Le MIDI que StageRig envoie (horloge, repères, sortie MIDI
  d'un instrument) suit son appareil de la même façon. La barre d'état signale
  quand un appareil disparaît et revient.
- **Un appareil audio décroche.** Une interface qui perd son alimentation, ou
  un clavier avec son propre audio USB éteint puis rallumé : StageRig garde
  votre choix dans **Audio...** et s'y reconnecte dans les deux ou trois
  secondes après son retour, entrées comprises. Entre-temps, il n'enregistre
  jamais un appareil de remplacement à la place de votre choix. Il en va de même
  quand le système de son de l'ordinateur redémarre. Cela marche avec les deux
  types d'appareil, ALSA et JACK, et même si la fenêtre **Audio...** est restée
  ouverte : StageRig ne laisse l'appareil tranquille que pendant que quelqu'un
  clique dans cette fenêtre.
- **Une entrée audio décroche.** L'interface d'un micro ou d'une entrée ligne
  est débranchée alors que la sortie est toujours là : les claviers continuent
  de jouer sans elle, la barre d'état le dit, et l'entrée est rouverte à son
  retour.
- **Le son s'arrête tout seul.** Si l'audio cesse d'arriver alors que
  l'appareil semble toujours ouvert, StageRig le remarque dans les trois
  secondes et le rouvre, en réessayant après 3, 3, 6, 6, 12 et 12 secondes et
  ainsi de suite, jusqu'à toutes les 30. Une entrée située sur un autre appareil
  que la sortie et qui arrête sans cesse le son est laissée de côté, pour que la
  sortie continue de jouer ; la barre d'état la nomme, et **Rouvrir l'audio**
  dans **Audio...** la réessaie (tout comme ouvrir et fermer cette fenêtre).
  Avec le type JACK, si trois réouvertures n'ont rien donné, c'est le système
  de son de l'ordinateur lui-même qui s'est arrêté : StageRig le relance (le
  son des autres applications saute un instant) et le son revient en quelques
  secondes. Avec le type ALSA, une interface connectée qui ne joue toujours pas
  après trois essais doit être éteinte puis rallumée ; la barre d'état le dit,
  et StageRig continue d'essayer.
- **StageRig se fige.** Si l'écran et le son restent tous deux immobiles
  pendant vingt secondes, le veilleur met fin à StageRig et le relance, comme
  après un plantage. Un écran figé alors que le son joue encore est laissé tel
  quel : le concert continue, et vous pouvez redémarrer StageRig entre deux
  morceaux. Le veilleur n'intervient pas pendant la première minute après un
  démarrage, le temps que les plugins se chargent.

La dernière ligne de défense est un second ordinateur : la même configuration
sur un autre portable, à travers la même interface audio ou une deuxième, prêt
à prendre le relais. Enregistrez la configuration sur les deux avant le concert.

## Combien de temps prend le chargement

Les sons chargent plusieurs plugins à la fois : un ensemble est donc prêt à peu
près dans le temps que demande son plugin le plus lent. Hammond B-3X met environ
sept secondes à démarrer sous Wine quoi qu'il se passe par ailleurs ; un son qui
l'utilise est donc prêt en sept secondes environ, et un ensemble de huit plugins
à peu près dans le même temps. Rouvrir la fenêtre d'un plugin est instantané.

Le nombre de plugins chargés en même temps est la moitié des threads de la
machine, entre quatre et douze ; `parallelLoads` dans le fichier de réglages
permet d'en décider autrement (voir *Les fichiers qu'utilise StageRig*).

## Formats de plugins

StageRig accueille les formats **VST3**, **CLAP**, **LV2** et **LADSPA**. Les
VST3 et CLAP Windows reliés par yabridge apparaissent comme des plugins
ordinaires de ce format.

Les plugins sont cherchés là où chaque format les place (`~/.vst3`, `~/.lv2`,
`~/.clap`, ainsi que `/usr/lib` et `/usr/local/lib` avec, à l'intérieur, `vst3`,
`lv2`, `clap` et `ladspa`), là où les distributions les placent (le
`/usr/lib/x86_64-linux-gnu/...` de Debian et d'Ubuntu, où se trouve leur Calf ;
le `/usr/lib64/...` de Fedora), et dans tout dossier ajouté avec **Scanner un
dossier...**.

Les plugins **CLAP** se chargent comme ceux de tout autre format. Un fichier
`.clap` peut contenir plusieurs plugins -- Surge XT livre le synthé et son rack
d'effets dans un seul fichier -- : chaque ligne de la fenêtre Plugins est donc
un plugin, pas un fichier.

Les paramètres à crans -- un sélecteur de forme d'onde, par exemple -- se calent
sur le cran le plus proche : la valeur qu'un plugin renvoie peut donc différer
légèrement de celle qui a été envoyée tout en désignant le même réglage. C'est
normal, et ce n'est pas le signe d'un réglage perdu.

## De bons plugins gratuits pour commencer

StageRig n'installe aucun plugin à lui en dehors du lecteur General MIDI, mais
Linux en a des gratuits assez bons pour la scène, et les distributions les
fournissent. Le paquet `stagerig-sounds` (voir
[Instruments échantillonnés gratuits](#instruments-échantillonnés-gratuits)) en apporte la
plupart (tous sur Arch). Ou bien une seule ligne installe de quoi monter un
ensemble qui marche ; appuyez ensuite sur **Scanner LV2** (et **Scanner VST3**,
**Scanner CLAP** quand un plugin existe dans ces formats) (les sons prêts
trouvent les leurs sans recherche) :

```sh
# Debian / Ubuntu / Mint
sudo apt install surge-xt setbfree zynaddsubfx-lv2 avldrums.lv2 \
                 dragonfly-reverb lsp-plugins-lv2 x42-plugins calf-plugins \
                 guitarix-lv2 zam-plugins
# Fedora
sudo dnf install setBfree zynaddsubfx lsp-plugins-lv2 lv2-calf-plugins guitarix zam-plugins
# Arch Linux
sudo pacman -S surge-xt ob-xf-lv2 setbfree dexed zynaddsubfx avldrums.lv2 dragonfly-reverb \
               lsp-plugins-lv2 x42-plugins-lv2 calf guitarix zam-plugins-lv2
```

Instruments :

- **Surge XT** -- un synthé sérieux : nappes, leads, basses, claviers, avec ses
  propres effets. La première chose à installer. (Fedora : depuis le site de
  Surge.)
- **OB-Xf** -- les Oberheim OB-X, OB-Xa et OB-8 : le gros synthé polyphonique
  cuivré du début des années 80 (*1999* de Prince, *Jump* de Van Halen). Fourni
  en paquet sur Arch ; ailleurs, son téléchargement Linux se trouve à
  <https://github.com/surge-synthesizer/OB-Xf/releases>. Entretenu par l'équipe
  de Surge.
- **setBfree** -- un orgue à roues phoniques avec une Leslie, et convaincant.
- **ZynAddSubFX** -- nappes, cordes, cloches, chœurs ; des milliers de presets.
- **AVL Drumkits** -- une batterie acoustique qui sonne comme une batterie, et
  se charge vite.
- Le **lecteur General MIDI** intégré assure le piano, la basse et tout le
  reste en attendant mieux.
- L'**échantillonneur** intégré joue des instruments enregistrés -- un vrai
  piano à queue pour commencer -- sans rien d'autre à installer que les
  enregistrements : voir *Instruments échantillonnés gratuits* ci-dessous.

Effets :

- **Dragonfly Reverb** -- des réverbérations hall, room et plate ; celle à
  mettre dans les effets master.
- **LSP Plugins** -- un studio complet : compresseurs, égaliseurs, limiteurs,
  gates, dé-esseurs. L'endroit où chercher pour tout travail de dynamique ou
  d'égalisation.
- **x42** -- des vumètres, un outil stéréo, un limiteur, un égaliseur, de
  l'auto-tune.
- **Calf** -- chorus, delay vintage, phaser, un saturateur façon lampes, ainsi
  qu'un orgue et un synthé mono maison.
- **Guitarix** -- amplis, baffles et pédales pour une guitare sur une entrée
  audio.
- **ZamAudio** -- ZamComp, ZamEQ2, ZamTube : simples et bons.

Pas en paquet, mais à aller chercher sur leurs propres sites, tous natifs
Linux : **Vital** (version gratuite), **Odin 2** (un synthé), **OB-Xf**
(ci-dessus ; en paquet sur Arch seulement), **Dexed** (le DX7), les gratuits
d'u-he **Tyrell N6**, **Podolski** et **Zebralette**, **Neural Amp Modeler**
(captures d'amplis), **Airwindows Consolidated** (des centaines d'effets dans un
seul plugin), **Cardinal** (un modulaire). Les plugins qui n'existent que pour
Windows passent par yabridge ; voir *Plugins Windows*.

## Instruments échantillonnés gratuits

Un instrument échantillonné est un jeu d'enregistrements d'un instrument réel,
note par note et du plus fort au plus doux. StageRig les joue lui-même, de deux
façons, et aucune ne demande de plugin :

| Les fichiers que vous avez | Ce qui les joue | Où les mettre |
|---|---|---|
| **SFZ** : un petit fichier `.sfz` et un dossier d'enregistrements (WAV, FLAC, AIFF ou Ogg) | **Instrument échantillonné (intégré)** | N'importe où : ajoutez le dossier dans **Options ▸ Sons et plugins ▸ Vos propres bibliothèques d'échantillons** |
| **Decent Sampler** : un fichier `.dspreset` et ses enregistrements, ou un seul fichier compressé `.dslibrary` | **Instrument échantillonné (intégré)** | Pareil : ajoutez le dossier |
| **SF2** ou **SF3** : un seul fichier soundfont | **Lecteur General MIDI (intégré)**, avec ce fichier comme soundfont | `~/.config/StageRig/Soundfonts/`, ou le dossier du système `/usr/share/sounds/sf2/` |

Quand une bibliothèque existe sous les deux formes, prenez le SFZ : il garde
tout ce que l'auteur a enregistré, et l'échantillonneur le lit sur le disque à
mesure que vous jouez ; il est donc prêt en moins d'une seconde et prend peu de
mémoire. Une soundfont est chargée en entier dans la mémoire.

**Le départ le plus rapide : StageRig Sounds.** 103 instruments gratuits en sept
packs, choisis et testés pour la scène : des pianos (un piano à queue, un piano
droit, un honky-tonk), des pianos électriques (Rhodes, Wurlitzer, CP-80, Pianet,
FM), basse, guitare, saxophone alto, quatre batteries sur les touches General
MIDI, un orchestre (cordes, cuivres, bois, harpe, timbales, un chœur), des
orgues, un clavecin, des claviers à mailloches, harmonica et accordéon, ainsi
que des instruments du monde et des percussions à main (congas, bongos, cajón,
un kit de percussions sur les touches General MIDI, ukulélé, banjo, cornemuse,
kalimba, harpe celtique et d'autres). Chaque pack contient aussi des sons
terminés faits avec ses instruments, et le pack Plugins (28 plugins gratuits) en
a d'autres faits avec ses synthés -- 196 en tout, sous **+ Ajouter un
instrument ▸ Son prêt** : voir [Sons prêts](#sons-prêts). Ils ne font pas
partie de StageRig ; ajoutez-les depuis le dépôt d'où vient StageRig :

    sudo apt install stagerig-sounds        # Debian, Ubuntu, Mint
    sudo dnf install stagerig-sounds        # Fedora
    sudo pacman -S stagerig-sounds          # Arch

Cela télécharge les sept packs (environ 6,1 Go, plus 0,65 Go pour les plugins)
dans `/usr/share/stagerig/instruments`, où StageRig les trouve sans rien à
ajouter, vérifie chacun d'eux, et apporte les réverbérations par lesquelles
passent les sons prêts (ainsi que les plugins gratuits de
[De bons plugins gratuits pour commencer](#de-bons-plugins-gratuits-pour-commencer)). Si
le téléchargement s'arrête -- pas de réseau, disque plein --,
`sudo stagerig-sounds` réessaie ; retirer le paquet retire les packs. Les mises
à jour arrivent avec celles du système.

Sans le paquet, **Options ▸ Sons et plugins ▸ Télécharger des sons et des
plugins...** récupère les packs que vous cochez dans `~/.local/share/sounds/sfz`
(les plugins dans `~/.local/share/stagerig`), et StageRig le propose de lui-même
la première fois qu'il démarre sans aucun d'eux. La même chose, depuis un
terminal :

    curl -fsSL https://github.com/dguedry/stagerig-sounds/releases/latest/download/install.sh | sh

Ils viennent de Salamander, FreePats, Karoryfer, Versilian et d'autres, sous
licences CC0 et CC BY, libres d'utilisation dans votre musique ; le
`CREDITS.txt` de chaque pack dit qui a fait quoi.

**Un piano à queue : Salamander.** Un Yamaha C5 enregistré par Alexander Holm à
seize niveaux de force, libre d'utilisation et de partage à condition de citer
l'auteur (Creative Commons Attribution 3.0). Le projet FreePats le conserve à
<https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html> en plusieurs
tailles :

| Téléchargement | Taille | Pour |
|---|---|---|
| SFZ, 48 kHz 24 bits, FLAC | 707 Mio | L'échantillonneur, en pleine qualité, avec le moins d'espace disque |
| SFZ, 48 kHz 24 bits, WAV | 1,18 Gio | L'échantillonneur, en pleine qualité |
| SFZ, 44,1 kHz 16 bits, WAV | 394 Mio | L'échantillonneur, sur un petit disque |
| SF2 | 296 Mio | Le lecteur General MIDI. Sans les bruits de pédale et de relâchement des touches |

**De quoi remplir un orchestre : VCSL.** La Versilian Community Sample Library
compte une centaine d'instruments -- pianos à queue et droits, clavecins,
orgues, harpes, flûtes à bec, saxophones, marimba, vibraphone, cloches,
batterie et percussions -- libres pour tout usage, sans obligation de citer
l'auteur (Creative Commons Zero). Elle se trouve à
<https://github.com/sgossner/VCSL> (6 Go une fois décompressée).

Pour ajouter une bibliothèque -- l'une de ces deux-là, ou toute autre en SFZ ou
Decent Sampler :

1. Téléchargez-la. La plupart des bibliothèques se présentent comme un seul
   fichier `.zip`.
2. Dans StageRig : **Options ▸ Sons et plugins ▸ Ajouter un fichier .zip...**,
   et choisissez-le. StageRig le décompresse dans un dossier à côté de lui (dans
   Téléchargements, par exemple) et ajoute ce dossier ; une fois que
   l'instrument joue, le `.zip` peut être supprimé. Vous l'avez déjà décompressé
   vous-même ? Prenez plutôt **Ajouter un dossier...**, et choisissez le dossier
   obtenu. Dans les deux cas, rien n'est copié : StageRig joue les instruments
   depuis ce dossier, laissez-le donc où il est. (Une bibliothèque Decent Sampler
   qui se présente comme un seul fichier `.dslibrary` est décompressée de la même
   façon.)
3. **Ajouter un instrument ▸ Instrument échantillonné (intégré)** : ses
   instruments sont dans le menu, classés par type de son.

Pas besoin de redémarrer : le menu regarde à nouveau chaque fois qu'il s'ouvre.
**Options ▸ Sons et plugins ▸ Vos propres bibliothèques d'échantillons** liste
chaque bibliothèque avec le nombre d'instruments qui y ont été trouvés ;
**Retirer**, à côté, l'enlève de la liste et ne touche pas au dossier. (Le
dossier d'une bibliothèque peut aussi aller dans
`~/.config/StageRig/Instruments/`, ou dans `/usr/share/stagerig/instruments/`
pour tous les utilisateurs de l'ordinateur.)

**Comment ils sont classés.** Les bibliothèques rangent leurs dossiers comme il
plaît à leurs auteurs -- VCSL suit le système d'un musée, avec ses pianos à
queue sous *Zithers* -- et StageRig ne s'y fie donc pas. Il lit le nom de chaque
instrument et le classe d'après le premier mot d'instrument qu'il y trouve :
*Grand Piano, Steinway B* sous Pianos et claviers, *Tenor Saxophone* sous Bois,
*Conga* sous Batterie et percussions. La même règle vaut pour toutes les
bibliothèques : celle que vous téléchargerez l'an prochain sera classée aussi.
Un nom sans aucun mot d'instrument connu de StageRig va sous **Autres** ;
renommez son fichier `.sfz` (*Clav.sfz* en *Clavinet.sfz*) pour le déplacer.

Un instrument enregistré de plusieurs façons se présente en plusieurs fichiers
-- *Baroque Alto Recorder - Staccato*, *- Sustain*, *- Keyswitch*. Le menu ne le
liste qu'une fois, et le choisir lance la version simple ; ses autres modes de
jeu sont dans sa liste **Presets...**, ensemble. Un fichier *keyswitch* contient
tous les modes de jeu à la fois, choisis par les touches les plus graves, et
vient en dernier dans la liste. Quand une bibliothèque a deux versions d'un même
instrument (Salamander en a une seconde, *Retuned*), chacune a sa propre ligne,
et elles partagent les enregistrements.

**Les instruments Decent Sampler.** Decent Sampler est un échantillonneur
gratuit pour lequel publient beaucoup de petits créateurs ; Pianobook
(<https://www.pianobook.co.uk/>, compte gratuit) propose des centaines
d'instruments gratuits à ce format, dont beaucoup de pianos, claviers, nappes et
textures enregistrés par des musiciens. StageRig les joue lui-même, sans rien
d'autre à installer : ajoutez le dossier de la bibliothèque comme ci-dessus, et
ses instruments sont dans le même menu, classés de la même façon. Une
bibliothèque qui existe à la fois en SFZ et en Decent Sampler n'est listée
qu'une fois, en SFZ. Les bibliothèques de Pianobook sont gratuites à jouer, mais
ne peuvent pas être redistribuées : chaque personne les télécharge depuis
Pianobook, et c'est pourquoi elles ne sont pas dans StageRig Sounds. Un son que
vous faites avec l'une d'elles peut quand même être partagé -- voir
[La bibliothèque communautaire](#la-bibliothèque-communautaire).

Ce qui est repris : les enregistrements et leur place selon les touches et la
force de jeu, les volumes, l'accordage, l'attaque et le relâchement, les round
robins, les bruits de relâchement et de pédale, et les boucles. Les boutons de
l'instrument partent de la position choisie par son auteur, et ceux qui changent
l'enveloppe du son ou un volume -- *Release*, *Attack*, un *Room mic* --
deviennent ses contrôles dans StageRig, sur ses pages Boutons physiques et sur la tablette
comme n'importe quels autres. Ce qui ne l'est pas : son propre écran, sa
réverbération et ses autres effets (utilisez ceux de StageRig), les boutons qui
allument et éteignent certains de ses éléments (il joue tel qu'il démarre), et
le bruit de fond qui joue sans qu'aucune touche soit enfoncée. Un instrument
fait uniquement de sons de synthétiseur, sans enregistrements, n'est pas listé.
Un instrument qui demande la version payante de Decent Sampler peut être
incomplet. Pour avoir l'écran et les effets propres à un instrument, le plugin
Decent Sampler lui-même tourne aussi sous Linux (gratuit, à
<https://www.decentsamples.com/>, VST3) : ajoutez-le comme instrument plugin.

Pour utiliser plutôt la version SF2 : mettez le fichier `.sf2` dans
`~/.config/StageRig/Soundfonts/`, ajoutez **Lecteur General MIDI (intégré)**, et
choisissez-la sous **Presets... ▸ Soundfont**.

**Ses contrôles.** Chaque instrument échantillonné a **Volume**, **Pan** et
**Expression**. Beaucoup en ont d'autres, nommés par leur auteur --
réverbération, relâchement, niveau d'un second micro --, et ceux-là apparaissent
sous ces noms. Tous sont sur les pages **Boutons physiques** de l'instrument : les boutons
de votre clavier les tournent donc et ses écrans les nomment ; une pédale ou un
fader s'assigne à l'un d'eux dans le panneau Contrôles, comme pour le paramètre
de n'importe quel plugin ; et le panneau d'instrument de la tablette a un curseur
pour chacun. **Fenêtre** les ouvre sous forme de simples curseurs sur
l'ordinateur. Un contrôle que le clavier déplace par son propre contrôleur MIDI
fait bouger avec lui le bouton et le curseur. La position de chaque contrôle est
enregistrée avec le son. (Salamander n'a que ces trois-là ; c'est un piano et
rien d'autre.)

**D'autres instruments.** Ces deux sites en listent des gratuits par type --
pianos, pianos électriques, orgues, guitares, basses, cordes, cuivres, bois,
batteries :

- FreePats, <https://freepats.zenvoid.org/> : la page de chaque instrument donne
  ses formats, ses tailles et sa licence.
- SFZ Instruments, <https://sfzinstruments.github.io/> : un catalogue de
  bibliothèques SFZ, gratuites et payantes.

Lisez la licence de chacun avant de le jouer contre rémunération ou de le
transmettre ; la plupart des gratuits demandent seulement que l'auteur soit
cité. Et jouez un nouvel instrument d'un bout à l'autre avant le concert : le
SFZ est une norme assez souple, et une bibliothèque faite pour un lecteur
utilise parfois quelque chose qu'un autre n'a pas -- un son de relâchement
manquant, une note qui ne répond pas. La ligne affiche **Recharger** en rouge,
avec la raison, si un instrument ne peut pas être lu du tout.

**Sur un autre ordinateur.** Une configuration nomme l'instrument, pas l'endroit
où il était. Installez-y le même instrument, dans `Instruments`, et la
configuration le trouve. Sans lui, la ligne dit que l'instrument n'est pas sur
cet ordinateur et il ne joue pas ; le reste du son joue comme d'habitude.

La place des instruments échantillonnés est sur un disque rapide (un SSD) :
l'échantillonneur y lit l'enregistrement de chaque note pendant qu'elle sonne.

## Des sons gratuits des grands éditeurs

Plusieurs des grands éditeurs de bibliothèques d'échantillons offrent de vraies
bibliothèques -- un orchestre, des pianos, des orgues, un synthé entier -- en
échange d'un compte gratuit. Elles tournent sous Windows ; sous Linux, elles
passent donc par [VST Environment](https://github.com/dguedry/vstenv) :
installez-le, ajoutez-y l'application de l'éditeur, connectez-vous, téléchargez,
et le plugin apparaît dans la fenêtre **Plugins** de StageRig comme n'importe
quel autre. Chacune est à vous pour de bon, sans limite de temps ; vérifié en
novembre 2026.

| Bibliothèque gratuite | Éditeur | Bien pour | S'installe avec |
|---|---|---|---|
| **Berlin Free Orchestra** -- 34 instruments de la série Berlin : cordes, cuivres, bois, percussions | Orchestral Tools | Nappes et lignes orchestrales, cordes sous un piano | SINE Player |
| **SINEfactory** -- ajoutez un titre, n'importe lequel, et tous sont à vous : Ratio (piano à queue), Roads (piano électrique), Clutch (orgue à roues phoniques), Crucible (orgue d'église), Spindle (piano feutré), Helix (cordes), Rotary (cuivres de big band), Crux (basses électriques) et d'autres | Orchestral Tools | Claviers, orgue, cuivres | SINE Player |
| **Layers** -- un orchestre entier qui joue des accords à partir d'une seule touche | Orchestral Tools | Grands finals, montées | SINE Player |
| **BBC Symphony Orchestra Discover** -- 34 instruments, environ 240 Mo | Spitfire Audio | Couches orchestrales sur un petit ordinateur | Application Spitfire Audio |
| **Spitfire Symphony Orchestra Discover** -- 44 instruments | Spitfire Audio | Couches orchestrales | Kontakt Player (Native Access) |
| **Komplete Start** -- Kontakt Factory Selection 2, Analog Dreams, Massive X Player, Guitar Rig 7 Player et d'autres, de 2 à 17 Go | Native Instruments | Nappes, synthés, chœur, amplis de guitare | Native Access |
| **The Free Orchestra** | ProjectSAM | Orchestre cinématographique | Native Access (Kontakt Player) |
| **Analog Lab Play** -- 100 sons de la V Collection d'Arturia, dont un piano à queue, un B-3 et des claviers de synthés vintage | Arturia | Un seul plugin avec un peu de tout | Arturia Software Center |
| **SampleTank 4 CS** -- 50 instruments, environ 4 Go | IK Multimedia | Les indispensables : claviers, basse, batterie, nappes | IK Product Manager |
| **HALion Sonic** avec les bibliothèques gratuites de Steinberg, dont Taped Vibes (un Wurlitzer) | Steinberg | Piano électrique, pianos | Steinberg Download Assistant |

La façon dont l'application de chaque éditeur se comporte dans VST Environment
est dans son [tableau de compatibilité](https://github.com/dguedry/vstenv#what-works).
SINE Player marche, mais ses champs de connexion n'affichent pas ce que vous
tapez : tapez avec soin, le texte y est. L'application Spitfire Audio s'ouvre et
permet de parcourir le catalogue, mais la connexion et l'installation par son
intermédiaire ne sont pas encore confirmées.

Trois choses à savoir avant de commencer :

- **Kontakt Player ou Kontakt complet.** Le Kontakt Player gratuit ne joue que
  les bibliothèques faites pour lui, celles qui s'installent par Native Access
  (toutes celles ci-dessus). Toute autre bibliothèque Kontakt -- la plupart des
  gratuites qu'on trouve sur le web, versions Kontakt de Pianobook comprises --
  tourne pendant 15 minutes puis s'arrête, sauf si vous possédez le Kontakt
  complet. Quand une bibliothèque gratuite existe aussi en **Decent Sampler** ou
  en **SFZ**, prenez cette version : StageRig la joue sans rien d'autre à
  installer (voir *Instruments échantillonnés gratuits*).
- **Spitfire LABS n'existe plus.** Spitfire a arrêté LABS le 31 octobre 2026 :
  on ne peut plus l'installer ni le retélécharger. Ses sons sont passés dans
  Splice INSTRUMENT, qui n'a pas encore été essayé dans VST Environment.
- **Pas pour StageRig :** les Muse Sounds ne jouent que dans MuseScore, et la
  version d'essai gratuite de Pianoteq rend certaines notes muettes et s'arrête
  au bout de 20 minutes. Pianoteq acheté pour de bon est un excellent piano
  natif Linux.

## Plugins Windows

**Options ▸ Sons et plugins ▸ Plugins Windows...** est la porte d'entrée (le
même bouton se trouve dans **Plugins...** sous le nom **Plugins Windows
(vstenv)...**). Il ouvre [VST Environment](https://github.com/dguedry/vstenv)
(vstenv), une application gratuite distincte qui installe les plugins Windows à
partir des installateurs et applications de leurs éditeurs (Native Access, l'IK
Product Manager et autres), met en place la couche de compatibilité Windows sous
laquelle ils tournent, et les relie à StageRig. Si elle n'est pas sur
l'ordinateur, le bouton propose de l'installer : un Flatpak, dans votre dossier
personnel, avec d'abord Flatpak lui-même s'il manque (le système demande votre
mot de passe pour cette étape ; le téléchargement de l'application fait environ
un gigaoctet).

Les plugins installés là apparaissent d'eux-mêmes dans StageRig, comme tout
plugin : StageRig surveille tous les dossiers où s'installent des plugins,
attend la fin d'une installation, examine les nouveaux fichiers, et la ligne
d'état dit *Prêts à ajouter : ...* quand ils sont dans **+ Ajouter un
instrument...**. Sur un ordinateur où StageRig n'a jamais fait de recherche, il
examine tout une fois, en commençant quelques secondes après le premier
démarrage et pendant quelques minutes. Seuls des fichiers qu'il n'a jamais
examinés déclenchent cela ; un plugin réécrit sur place, un pont après une mise
à jour, ne change rien, et **Scanner** dans **Plugins...** est toujours là pour
ce cas. Un plugin qui se bloque pendant l'examen est listé dans **Plugins...**
comme désactivé ; un plugin qui refuse de se charger est nommé dans la dernière
ligne de la recherche sous *Impossibles à charger* et réessayé à la recherche
suivante, et l'onglet Health de vstenv sait en général pourquoi.

Rien dans StageRig ne dépend de vstenv : toute installation de
[yabridge](https://github.com/robbert-vdh/yabridge) convient, par les mêmes
dossiers, et d'autres dossiers peuvent être ajoutés avec **Scanner un
dossier...**. Si vous installez Wine vous-même, StageRig utilise le même Wine
que votre session de bureau : un plugin qui tourne depuis un terminal tourne
donc aussi depuis le lanceur.

Pendant que l'installateur d'un éditeur remplace un plugin, le fichier relié
manque un bref instant. StageRig signale *le lien yabridge pointe vers un
fichier manquant* au lieu de désactiver le plugin ; relancez une recherche une
fois l'installation terminée.

## Quand quelque chose ne va pas

| Ce que vous voyez | Ce que cela signifie | Que faire |
|---|---|---|
| *... s'est arrêté (...). Redémarrage...* dans la barre d'état | Un plugin a planté ou s'est bloqué. Seul ce plugin est touché, et il revient tout seul. | Rien. Si l'un d'eux recommence sans cesse, prenez un autre plugin pour ce son. |
| La ligne d'un instrument est rouge, avec **Recharger** au lieu de **Fenêtre** | Ce plugin a été relancé trois fois en une minute, a encore planté et est resté éteint. | Appuyez sur **Recharger** pour réessayer. |
| *StageRig s'est arrêté et a redémarré tout seul* | StageRig a planté et le veilleur l'a relancé, sur le même morceau. | Appuyez sur Lecture si une piste d'accompagnement tournait. Notez ce que vous étiez en train de faire et signalez-le. |
| Un plugin affiche *Désactivé* dans la fenêtre Plugins | Il s'est bloqué deux fois pendant la recherche, ou vous l'avez retiré. | Sélectionnez-le et appuyez sur **Retirer la sélection** pour lui donner une nouvelle chance ; **Vider la liste** oublie tous les plugins, y compris ceux désactivés, pour une recherche à partir de zéro. |
| Un plugin affiche une boîte de dialogue chaque fois qu'il est examiné (pas de licence, une démo insistante) | Il est chargé chaque fois que son dossier est scanné. | Sélectionnez-le dans **Plugins...** et appuyez sur **Retirer la sélection** : il est désactivé et les recherches suivantes le laissent tranquille, jusqu'à ce que vous le réactiviez de la même façon. |
| *N coupures* ou *N sous-alimentations* qui grimpe pendant que vous jouez | Les plugins, ou l'ordinateur, ne tiennent pas le rythme du tampon. | Augmentez la taille du tampon dans **Audio...**, ou vérifiez l'ordonnancement temps réel. |
| *horloge tenue par une autre application* | Une autre application audio impose la taille du tampon du système. | Fermez-la, ou réglez sa taille de tampon sur la même valeur. |
| *Le système de son de l'ordinateur s'est arrêté. StageRig le relance* | Avec le type JACK : le système de son (PipeWire) est là mais ne fait plus passer de son, en général après le blocage d'un appareil USB. | Rien : StageRig le relance et le son revient en quelques secondes (le son des autres applications saute aussi). `restartSoundSystem` dans le fichier de réglages désactive cela. |
| *L'entrée ... a disparu ; StageRig continue de jouer sans elle* | L'interface d'une entrée audio a été débranchée ou éteinte. | Rien : les claviers continuent de jouer, et l'entrée est rouverte à son retour. |
| *... est connecté mais ne joue pas. Éteignez-le et rallumez-le* | Une interface de type ALSA qui s'ouvre et ne donne aucun son, trois fois de suite. | Éteignez-la et rallumez-la, ou débranchez-la quelques secondes. StageRig continue d'essayer, plus lentement, pour ne pas bloquer l'audio d'un clavier USB. |
| *... n'a pas de place sur sa connexion USB pour son audio* | Deux appareils audio USB 1.1 (une interface ancienne, l'audio intégré d'un clavier) partagent un même groupe de prises USB, où il n'y a de place que pour l'un d'eux. | Branchez-en un sur une prise d'un autre groupe, ou sur un hub USB 2.0 avec une voie par prise, ou éteignez l'autre ; puis **Rouvrir l'audio**. |
| *Le système de son de l'ordinateur ne répond plus* | Un appareil audio USB s'est bloqué (le journal du noyau dit *usb_set_interface failed (-110)*), et PipeWire reste coincé à l'attendre. | Éteignez et rallumez cet appareil, ou débranchez-le quelques secondes. StageRig continue de tourner pendant ce temps et reprend l'appareil ensuite. |
| Avec ALSA, aucun son, et le journal dit *sound card N still in use by another application* | Une autre application, qui ignore le partage de la carte son du bureau (un ancien serveur JACK, ou une application qui parle directement à la carte), tient l'interface ouverte. | Fermez cette application et appuyez sur **Rouvrir l'audio**, ou choisissez JACK. |
| Des parasites ou des craquements sur une interface USB avec le type ALSA | Le tampon est inférieur à 128 échantillons, ou l'entrée est sur un autre appareil que la sortie. | Réglez 256 (ou 128) dans **Audio...**, et la même interface en entrée et en sortie ; la ligne d'état dit lequel des deux est en cause. |
| De brefs parasites après **Enregistrer** pendant que vous jouez | Un plugin se tait pendant qu'on lui demande ses réglages. L'enregistrement automatique attend deux secondes de silence ; **Enregistrer** n'attend pas. | Appuyez sur **Enregistrer** entre les morceaux plutôt qu'en plein morceau. |
| Aucun son, plugin chargé | Instrument éteint, zone de clavier ou plage de vélocité qui exclut ce que vous jouez, gain au minimum, ou mauvais canal MIDI. | Vérifiez les contrôles de l'instrument ; le clavier à l'écran permet de mettre le contrôleur hors de cause. |
| *X a disparu : rebranchez-le et il sera repris.* | Un appareil MIDI s'est déconnecté. Tout ce qu'il tenait a été relâché. | Vérifiez son câble et son alimentation. Il se reconnecte tout seul, et *X est connecté* le dit. |
| *X : reconnexion faite.* | Un appareil USB a décroché un instant puis est revenu. | Rien : ses ports ont été rouverts. Si cela se répète, changez le câble ou branchez-le sur un port de l'ordinateur lui-même plutôt que sur un hub. |
| *Audio : X a disparu. Rallumez-le : StageRig se reconnecte de lui-même.* | L'appareil audio que vous avez choisi a disparu. | Vérifiez son alimentation et son câble. *X est de retour : son rétabli* suit dans les deux secondes environ après son retour. |
| *Audio : X a cessé de jouer. StageRig le rouvre.* | Le son s'est arrêté alors que l'appareil est toujours connecté. | En général rien : *de retour* suit. Si cela se répète, voir *Aucun son du tout* ci-dessous. |
| *Audio : l'entrée X arrête sans cesse le son ; StageRig joue donc sans elle.* | Cet appareil d'entrée est coincé et bloquait la sortie. | Vérifiez-le, puis appuyez sur **Rouvrir l'audio** dans **Audio...**. Un redémarrage de l'ordinateur débloque un appareil coincé. |
| Le clavier est muet après avoir été branché | L'entrée est réglée sur un autre appareil, souvent affiché comme *(déconnecté)*, ou sur le mauvais canal. | Vérifiez l'**Appareil MIDI** et le **Canal** de l'entrée. Un clavier peut avoir plusieurs ports : jouez sur celui de ses touches (sur un Studiologic SL, *SL CTRL*). **Options ▸ Entrées ▸ Rechercher les appareils MIDI** n'est qu'un dernier recours. |
| Un boîtier de pads, de boutons ou une pédale ne fait rien, et Apprendre MIDI ne l'entend pas | StageRig n'écoute que les appareils sur lesquels sont vos entrées : un second appareil n'est pas entendu tant qu'il n'appartient pas à l'une d'elles. | Sélectionnez l'entrée du clavier et appuyez sur **Ajouter un contrôleur...** sous son appareil MIDI, puis cochez l'appareil. Ses boutons peuvent alors être appris comme ceux du clavier. |
| La fenêtre **Apprendre** continue d'attendre | Elle n'entend pas la commande : celle-ci est sur un clavier que StageRig n'écoute pas, ou n'envoie rien. Quand elle en entend une qui ne convient pas, elle dit pourquoi. | Vérifiez que le clavier est le périphérique MIDI d'une entrée ; **Options ▸ Entrées ▸ Moniteur MIDI...** montre ce qui arrive. |
| Aucun son du tout, même avec **Test** dans **Audio...** | Le volume Linux de cette interface est baissé, ou le système de son est bloqué : une entrée coincée sur le même appareil retient aussi la sortie. | Montez **Volume Linux** dans **Audio...**. Si ce n'est pas cela, appuyez sur **Rouvrir l'audio** ; si c'est toujours muet, choisissez une autre entrée (ou aucune) pour StageRig. Un redémarrage de l'ordinateur débloque un appareil coincé. |
| Un clavier avec son propre audio USB se déconnecte toutes les quelques secondes | Sa sortie numérique (IEC958) a été choisie, et certains claviers ne savent pas la jouer. | Choisissez plutôt sa sortie analogique (par exemple *SL Analog Stereo*), dans **Audio...** et dans les réglages de son du système. |
| Les changements de programme du clavier ne font rien | Ils arrivent sur un canal que l'entrée ne surveille pas, ou **Répondre aux changements de programme** est désactivé. | Réglez **Sur canal** sur *N'importe quel canal* ; cochez **Répondre aux changements de programme**. **Options ▸ Entrées ▸ Moniteur MIDI...** montre le canal sur lequel chacun est arrivé et pourquoi il a été ignoré. |
| Un changement de programme change tous les claviers, la partie ou le morceau, au lieu d'un seul son | **Changement de programme : la partie** ou **le morceau** est choisi. | Choisissez **Changement de programme : un son** (fenêtre du morceau ou **Options > Entrées**) ; la ligne d'état dit ce qu'a fait chaque appui. Voir *Ce que change un changement de programme*. |
| **Partie suivante** semble ne rien faire pendant que la piste d'accompagnement joue | Les parties du morceau prennent effet **à la fin de la partie** : le changement attend la fin de la partie en cours (le panneau affiche *> Chorus*), et si rien n'est demandé, la piste passe de toute façon à la partie suivante. | Réglez **Une partie demandée commence** sur *à la mesure suivante* (fenêtre du morceau) pour avancer sans attendre ; voir *Quand un changement de partie prend effet*. |
| Un saut tombe à côté du temps | Le tempo ou le **Premier temps** du morceau ne correspond pas aux fichiers. | Corrigez-les sous **PISTE D'ACCOMPAGNEMENT** (Trouver le tempo, les boutons de temps) jusqu'à ce que le clic tombe sur la musique. |
| Une note reste bloquée | Un plugin a manqué une fin de note. | Appuyez sur **PANIQUE**. |
| *Fait par un StageRig plus récent* à l'ouverture d'une configuration | Le fichier a été enregistré par une version plus récente. Ce que cette version-ci ne connaît pas -- un effet plus récent, un réglage plus récent -- n'a pas été chargé. | Mettez StageRig à jour. En attendant, **Enregistrer** demande avant d'écraser le fichier, quitter garde plutôt vos changements dans l'enregistrement automatique, et **Enregistrer sous...** garde une copie séparée. |
| La liste des paramètres semble sans fin | Un plugin qui liste ses contrôleurs MIDI pour chaque canal. | Tapez dans le champ de recherche ; voir *Assignations MIDI*. |
| Une fenêtre de plugin vide qui ne répond pas | Un plugin fait uniquement pour l'extension d'édition audio d'un DAW. | Utilisez la version ordinaire du plugin. |
| La tablette n'obtient pas de réponse alors que le navigateur de l'ordinateur ouvre la page | Le pare-feu de l'ordinateur. | Voir *Si la tablette n'arrive pas à se connecter*. |
| La tablette affiche un rectangle noir au lieu du plugin | La session de bureau n'a pas d'affichage X pour la recopie d'écran. | Installez `xwayland` et rouvrez votre session. |
| Les touchers sur la tablette tombent ailleurs | Une autre fenêtre recouvre celle du plugin sur l'ordinateur. | Écartez-la ; voir *Afficher la fenêtre d'un plugin*. |
| La fenêtre d'un plugin Spitfire (BBC Symphony Orchestra, LABS, Originals) se bloque ou fait planter le plugin la première fois qu'elle s'ouvre | Elle est dessinée avec OpenGL, qui provoque une erreur sous Wine. | Dans le préfixe Wine, ouvrez `drive_c/users/<you>/AppData/Roaming/Spitfire Audio/Settings/<plugin>.settings`, changez `defaultOpenGL` de `1` à `0`, puis appuyez sur **Recharger**. L'aspect est le même. |

### Pas à pas, sur scène

**Aucun son du tout.**

1. Jouez sur le clavier à l'écran. S'il sonne, le problème vient du clavier ou
   de son entrée : passez à *Un clavier est muet*.
2. Regardez si la barre d'état affiche un message *Audio :*, et attendez deux ou
   trois secondes : un appareil qui a décroché est reconnecté tout seul.
3. Appuyez sur **PANIQUE** : un plugin est peut-être resté muet ou coincé.
4. Ouvrez **Audio...**. Vérifiez l'appareil de sortie, et que **Volume Linux**
   est monté. Appuyez sur **Test**.
5. Appuyez sur **Rouvrir l'audio**.
6. Toujours rien, alors que l'appareil est branché et allumé : éteignez-le et
   rallumez-le ; StageRig se reconnecte à son retour.
7. En dernier recours : quittez StageRig et relancez-le. Il revient sur le même
   morceau et les mêmes sons.

**Un clavier est muet.**

1. Regardez le vumètre de l'entrée dans la liste Entrées pendant que vous
   jouez : s'il bouge, les notes arrivent et le problème vient du son
   (instrument éteint, plage, niveau).
2. Sinon, vérifiez l'**Appareil MIDI** et le **Canal** de l'entrée. Un appareil
   affiché comme *(déconnecté)* n'est pas là : vérifiez son câble et son
   alimentation.
3. Un clavier à plusieurs ports doit utiliser celui de ses touches (sur un
   Studiologic SL, *SL CTRL*).
4. **Options ▸ Entrées ▸ Rechercher les appareils MIDI**, en dernier recours.

**Une note reste bloquée.** Appuyez sur **PANIQUE**. Un clavier qui se
déconnecte relâche tout de lui-même ; une note qui reste bloquée vient d'un
plugin qui a manqué une fin de note.

**Craquements, clics ou coupures.**

1. La ligne d'état dans **Audio...** nomme les causes habituelles : une entrée
   sur un autre appareil que la sortie, un tampon trop petit, pas
   d'ordonnancement temps réel.
2. Augmentez le tampon d'un cran (de 128 à 256). Avec le type ALSA, c'est
   **Taille du tampon** dans la partie basse de **Audio...** ; avec JACK,
   **Taille du tampon** en haut.
3. Laissez coché **Garder le processeur à pleine vitesse tant que StageRig
   tourne**.
4. Fermez les autres applications audio.
5. *N coupures* qui grimpe dans la barre d'état, c'est un plugin qui répond en
   retard ; *N sous-alimentations*, c'est l'interface qui se retrouve à sec. Dans
   les deux cas : un tampon plus grand, ou un son plus léger.
6. Si cela a commencé après qu'un appareil audio a décroché puis est revenu,
   redémarrez StageRig une fois et mettez-le à jour : une ancienne version
   perdait la priorité temps réel de l'audio à la première reconnexion.

*Choisir une taille de tampon* et *Quand le son craque*, sous *Réglages audio et
latence*, reprennent chacun de ces points.

**StageRig s'est figé.** Si le son continue, finissez le morceau et redémarrez
StageRig entre deux morceaux. Si l'image et le son se sont tous deux arrêtés, il
redémarre tout seul en une vingtaine de secondes (sauf pendant la première
minute après un démarrage).

### Le journal

Tout ce que StageRig et ses plugins signalent est écrit dans
`~/.config/StageRig/stagerig.log`, quelle que soit la façon dont StageRig a été
lancé : un problème survenu en concert peut donc être examiné après coup. Le
journal précédent est gardé sous `stagerig.log.1` une fois passé 10 Mo. Chaque
démarrage commence par `=== StageRig started <date> ===`. Les lignes à
chercher :

| Ligne | Signification |
|---|---|
| `[audio-watch HH:MM:SS] Audio: ... has gone` / `... is back: sound restored` | Un appareil audio a disparu puis est revenu, avec les heures. |
| `[audio-watch] reopening: out '...', in '...' (attempt N)` | StageRig a rouvert l'audio ; un N élevé signifie un appareil qui refusait de s'ouvrir. |
| `[audio-watch ...] ... stopped playing` | Le son s'est arrêté alors que l'appareil était toujours connecté. |
| `[audio-watch HH:MM:SS] N underruns on ...` | L'interface audio s'est retrouvée à sec N fois (clics ou trous), avec la taille du tampon à ce moment-là. S'il y en a beaucoup, il faut un tampon plus grand. |
| `[audio-watch ...] ... the computer's sound system has stopped running` | PipeWire ne faisait plus passer de son ; StageRig l'a relancé. |
| `[audio-watch ...] ... the input ... has gone` / `... is back` | L'interface d'une entrée audio a disparu puis est revenue ; la sortie a continué de jouer. |
| `[watch] StageRig stopped (...); starting it again` | StageRig a planté et a été relancé. |
| `[watch] ... not starting it again` | Le veilleur a renoncé après des échecs répétés au démarrage. |
| `[watch] StageRig has stopped responding` | StageRig s'est figé et a été relancé. |
| `[audio] ...` en haut | Les réglages audio avec lesquels il a démarré. |

Les lignes qui commencent par une heure et le nom d'un plugin entre crochets
viennent de ce plugin (les plugins Windows sont bavards ; l'essentiel est sans
gravité). `scripts/stagerig-check`, dans le code source, vérifie la machine sans
rien changer. Quand vous signalez un problème, joignez le journal et dites ce que
vous faisiez et à quel moment.

## Les fichiers qu'utilise StageRig

| Chemin | Ce que c'est |
|---|---|
| `~/.config/StageRig/stagerig.log` | Le journal : ce qui s'est passé, avec les heures (voir *Le journal*). |
| `~/.config/StageRig/StageRig.settings` | Fenêtre, appareil audio, dossiers à scanner, plugins connus, options de réglage fin. |
| `~/.config/StageRig/autosave.stagerig.json` | L'enregistrement automatique, réécrit au fil de l'eau. |
| `<name>.stagerig.json.bak`, `<name>.stagerig.json.history/` | À côté de votre fichier de configuration : l'enregistrement précédent, et des versions antérieures datées. |
| `~/.config/StageRig/mapping-templates.json` | Vos modèles d'assignations enregistrés pour chaque plugin. |
| `~/.config/StageRig/Knob layouts/` | Vos dispositions de boutons, un fichier `*.stagerig-controls` chacune : importez-les et exportez-les avec le bouton **Boutons physiques** d'un instrument. |
| `~/.config/StageRig/icons/` | Les icônes de plugins gardées en cache. |
| `~/.config/StageRig/Instruments/` | Les instruments échantillonnés pour l'échantillonneur intégré : un dossier chacun, avec son fichier `.sfz` et ses enregistrements. |
| `~/.config/StageRig/Instrument levels.json` | De combien le niveau de chaque instrument échantillonné que vous avez ajouté est corrigé pour s'accorder aux autres, afin de ne le mesurer qu'une fois. |
| `~/.config/StageRig/My sounds/` | Les sons prêts que vous avez enregistrés, un fichier `.stagerig-sound` chacun. |
| `~/.config/StageRig/My effects/` | Les effets prêts que vous avez gardés, un fichier `.stagerig-effects` chacun. |
| `~/.config/StageRig/Sample libraries.txt` | Les dossiers de bibliothèques d'échantillons ajoutés dans **Options ▸ Sons et plugins ▸ Vos propres bibliothèques d'échantillons**, un par ligne. |
| `~/.config/StageRig/Looks/` | Des couleurs à vous, si vous en voulez : voir ci-dessous. |
| `~/.config/StageRig/RecentlyCrashedPluginsList` | Le plugin en cours d'examen, au cas où StageRig lui-même s'arrêterait pendant une recherche. |
| `~/.config/StageRig/Plugins seen.json` | Les fichiers de plugins que StageRig a déjà examinés, pour que seuls les nouveaux déclenchent une recherche. |
| `~/.config/StageRig/Stand-ins.json` | Les instruments de remplacement que vous avez choisis avec **Se souvenir de ces choix**. |
| `~/.config/StageRig/StageRig.settings.unreadable-<date>` | Un fichier de réglages qui n'a pas pu être lu (une coupure de courant peut en tronquer un), mis de côté ; StageRig démarre avec des réglages neufs. |
| votre `*.stagerig.json` | Votre configuration. Gardez-la où vous voulez. |
| `<your setup>.charts/` à côté | Les partitions et les fichiers d'accompagnement des morceaux, copiés là quand vous les ajoutez, pour que la configuration et ses fichiers voyagent ensemble. Un fichier MIDI modifié y garde sa première version sous `<name>.orig.mid`. |

Le lecteur General MIDI est FluidSynth (*libfluidsynth3*, *fluidsynth-libs* chez
Fedora) avec GeneralUser GS de S. Christian Collins, tiré du pack Plugins de
StageRig (son dossier `Soundfonts`) ; sans le pack, c'est la soundfont
qu'installe votre distribution (*fluid-soundfont-gm*).
**Options ▸ Sons et plugins ▸ Choisir une soundfont...** en choisit une autre, et
ce choix est conservé. Les noms dans ses menus sont ceux de la soundfont. Sa
réverbération et son chorus sont réglés comme le recommande l'auteur de
GeneralUser (les CC 91 et 93 des notes y envoient), et les messages GS et GM par
lesquels commencent les fichiers MIDI (réinitialisation, une partie transformée
en partie de batterie) lui parviennent.

Pour créer votre propre habillage, mettez un fichier texte dans le dossier
`Looks`, avec le nom sous lequel il doit apparaître dans **Options ▸ StageRig ▸
Couleurs** (`Dusk.txt`), et une ligne pour chaque couleur que vous changez :

    from Vivid
    accent #35d0b5
    amber  #ffb000

`from` nomme l'habillage de départ (Calme si vous l'omettez). Les couleurs sont
`bgDark`, `bgPanel`, `bgRow`, `bgRaised`, `bgPane`, `bgPaneRow`, `border`,
`accent`, `accentDim`, `amber`, `amberDim`, `gold`, `text`, `textDim`,
`selected` (la ligne choisie dans une liste) et `heading` ; `glow yes` met la
lumière douce derrière l'en-tête de la tablette. Une ligne que StageRig ne peut
pas lire est ignorée, ce n'est jamais une erreur.

Des options avancées peuvent être réglées dans `StageRig.settings` :
`parallelLoads` (combien de plugins se chargent à la fois ; par défaut la moitié
des threads de la machine, de 4 à 12), `parallelBridgedLoads`,
`bridgedColdStartSolo`, `pipewireQuantum` (la taille du tampon),
`pipewireTakeover`, `restartSoundSystem` (mettez `0` pour empêcher StageRig de
relancer un système de son qui s'est arrêté ; activé par défaut),
`parallelScans` (combien de plugins sont examinés à la fois pendant une
recherche) et `remotePort` (le port de la page de la tablette, 7777 sauf
réglage contraire).

Depuis un terminal, `StageRig path/to/setup.stagerig.json` ouvre cette
configuration au lieu de la dernière, et `StageRig --tempo song.mp3` affiche le
tempo et le premier temps d'un enregistrement, puis quitte.

## Aide-mémoire clavier et souris

| Action | Où |
|---|---|
| Double-cliquer sur une barre de niveau, de pan, de transposition ou de courbe | La remet à sa valeur neutre. De même pour un volume master, le niveau d'un effet partagé et un niveau d'entrée (0 dB), le pitch bend à l'écran (au centre) et la quantité d'un effet partagé dans un son (-12 dB). |
| Cliquer sur une barre sans glisser | Ouvre son nombre à la saisie, un instant plus tard (un second clic dans cet instant est un double-clic, qui la remet à sa valeur neutre). |
| Glisser les poignées d'un curseur de plage | Règle les limites basse et haute d'une zone de clavier ou d'une plage de vélocité. |
| Taper dans le sélecteur de paramètres | Filtre des milliers de paramètres ; les flèches et les touches Page déplacent, Entrée choisit, Échap annule. Entrée, Espace ou Bas l'ouvre depuis le clavier. |
| `A S D F G H J K` / `W E T Y U` | Touches blanches et noires du clavier à l'écran. |
| `Z` / `X` | Décale le clavier à l'écran d'une octave vers le bas ou vers le haut. |
| Double-cliquer sur le niveau d'une partie de la piste d'accompagnement dans la fenêtre du morceau | Retour à 0 dB : la partie telle qu'elle est dans le fichier. |
| Le piano roll (**Modifier les notes...**) | Un double-clic ajoute une note (sur une note : la supprime) ; glissez son bord droit pour changer sa durée ; Suppr retire la sélection ; les flèches la déplacent d'un cran (Maj : d'une octave) ; Maj+clic ajoute à la sélection et `Ctrl+A` sélectionne tout ; Alt permet de glisser hors de la grille ; Ctrl+molette zoome et Maj+molette défile latéralement ; Espace lance la lecture ; `Ctrl+Z` et `Ctrl+Shift+Z` (ou `Ctrl+Y`) annulent et rétablissent ; `Ctrl+S` enregistre. |
| La fenêtre de la partition | Les flèches, Espace ou Page préc. / Page suiv. tournent les pages d'un PDF ; Ctrl+molette zoome ; `Ctrl+S` enregistre une partition tapée. |
| La ligne de temps dans la fenêtre du morceau | Un clic place le repère (Lecture part de là) ; un double-clic commence une partie ; glisser un drapeau le déplace (il se cale sur les mesures ; Alt : libre) ; un double-clic sur une partie la renomme ; clic droit : vamp, aller, retirer ; Suppr retire celle qui est sélectionnée ; les flèches la décalent légèrement ; Ctrl+molette zoome ; Espace lance la lecture. |
| Cliquer sur le nom ou le temps d'une partie dans la liste sous la ligne de temps | Le modifie avec précision. |
| Échap | Ferme une boîte de dialogue. |

## Annexe : si vous connaissez Ableton Live

Les éléments se correspondent, mais le centre de gravité est différent. Live est
construit autour des pistes ; StageRig est construit autour du clavier que vous
avez devant vous et du son sur lequel il est, comme le sont les patches d'un
piano de scène.

| Dans Live | Dans StageRig | La différence |
|---|---|---|
| Un **Set** (le fichier) | le fichier de **configuration**, `*.stagerig.json` | tout l'ensemble : entrées, sons, morceaux, set lists, états des plugins |
| Une **piste** MIDI avec *MIDI From* sur un appareil et un canal | une **entrée** : un clavier, ou un de ses canaux | une entrée n'est pas un son ; c'est l'endroit d'où viennent les notes, et elle contient 128 sons |
| La **chaîne de devices** de la piste (Instrument Rack avec des chaînes, des zones de clavier et de vélocité, des effets) | un **son** : des instruments avec des zones de clavier et des plages de vélocité, chacun avec sa propre chaîne MIDI et ses effets, puis les effets du son après eux | un son est un patch de votre concert ; un changement de programme venu du clavier passe à un autre, et seul le son de ce clavier change |
| Changer de son : armer une autre piste, ou le sélecteur de chaînes d'un Rack | sélectionner un autre son (touches, pédale, clic, tablette) | rien à armer ; chaque clavier change indépendamment |
| Une piste audio avec des effets | une **entrée audio** dont les sons sont des effets | la réverbération du chant avance d'un cran au pied, comme n'importe quel son |
| *Audio To* | la **sortie** de l'entrée, une paire de canaux de l'interface avec des effets master et un volume | |
| Une **scène** par morceau, ou un Set par morceau | un **morceau** : un son par entrée, un tempo, des notes, des partitions, une piste d'accompagnement | un seul endroit qui dit sur quoi est chaque clavier pour ce titre |
| Les repères dans l'arrangement ; un clip en boucle | les **parties** du morceau sur la piste d'accompagnement ; un **vamp** | les sauts tombent à la fin de la partie en cours, ou à la mesure ou au temps suivant (comme la quantification de lancement), en rythme |
| Les clips audio et MIDI de l'arrangement | les **fichiers audio** et les **fichiers MIDI** du morceau, chaque partie MIDI jouant sur un instrument de votre choix | les instruments des fichiers MIDI se trouvent dans un son de l'entrée *Piste d'accompagnement*, que le morceau sélectionne |
| Le mode MIDI Map | les **assignations MIDI**, avec Apprendre, dans le son | propres à chaque son : une pédale fait donc des choses différentes dans des sons différents |
| Une **set list** dans Live demande un plugin ou un modèle | une **set list** : les morceaux dans l'ordre, parcourus à la pédale ou sur la tablette | intégrée |
