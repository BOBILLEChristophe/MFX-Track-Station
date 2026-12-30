# MFX Track Station

*[English version](README.en.md)*

Centrale numérique DIY compatible mfx® sur ESP32, pour piloter des locomotives Märklin au format mfx, ainsi qu'en DCC et en Motorola MM2, sans Gleisbox ni Central Station. Le signal de voie est généré par le périphérique RMT de l'ESP32.

*Anciennement directMFX_ESP32 : les anciens liens redirigent ici.*

Ce projet fait l'objet d'un fil sur le forum 3R : https://forum.3rails.fr/t/controler-vos-trains-mfx-depuis-un-arduino-due-sans-passer-par-la-gleisbox/27563

> /!\ Projet en cours de développement, mais fonctionnel : des locomotives mfx se pilotent depuis Rocrail.

### Ce qui fonctionne aujourd'hui

- **Signal mfx** généré par le RMT de l'ESP32 : vitesse (127 crans), direction et fonctions F0 à F31 : F0 à F15 avec la vitesse, F16 et au-delà une par une (commande `100`, Krauss 3.1.6), envoyées aussitôt puis répétées à tour de rôle par le rafraîchissement.
- **Pilotage depuis Rocrail** en WiFi, avec le protocole de la CS2 (port TCP 15731). Rocrail peut se déconnecter et se reconnecter sans redémarrer la centrale.
- **La centrale se comporte comme une Gleisbox Märklin**, et Rocrail (option **Master** du pilote MBUS) comme la MS2 : posez une locomotive mfx sur la voie, la centrale la trouve et la signale à Rocrail, qui lui donne une adresse, lit son nom et **crée la locomotive dans sa liste**. Rien à déclarer, ni dans `src/main.cpp`, ni à la main dans Rocrail (pensez seulement à enregistrer le plan). Essayé avec quatre locomotives (deux décodeurs ESU, deux Märklin).
- **DCC et MM2, comme la Gleisbox** : les locomotives DCC (identifiants 0xC000 + adresse) et Motorola MM2 (adresses 1 à 80) se pilotent depuis Rocrail ou la MS2 (vitesse, sens, fonctions : F0 à F28 en DCC, F0 à F4 en MM2). Le signal et le rafraîchissement reprennent ceux d'une Gleisbox relevés avec un renifleur : demi-bits DCC de 58 et 100 µs, préambule de 21 bits, crans 14, 28 ou 128 réglés par le maître ; trames MM2 de 208 µs envoyées deux fois ; un paquet par locomotive à chaque tour, puis environ 30 ms de mfx. Toute locomotive commandée une fois reste rafraîchie, même hors de la voie (la liste est gardée en mémoire ; commande série `L`).
- **Plusieurs locomotives** (16 mfx au plus pilotées en même temps, 32 DCC et 32 MM).
- **Présence des locomotives** : chacune est interrogée à tour de rôle, comme le fait la MS2, ce qui garde son inscription ; le moniteur série signale une locomotive qui quitte la voie ou qui y revient.
- **Bus CAN et MS2** : une MS2 branchée sur le bus CAN de la Box pilote la centrale en esclave (liste des locomotives avec leurs noms, vitesse, sens, fonctions), Rocrail restant le maître et suivant ce qui est fait sur la MS2 (voir plus bas).
- **Suppression d'une locomotive**, comme sur la MS2 (ordre du maître, ou commande `D` du moniteur série).
- **Protection contre les courts-circuits** : la voie est coupée au-delà du seuil (1 A par défaut) et ne repart que sur un Go de Rocrail.
- **FreeRTOS** : chaque fonction (signal, réception, surveillance du courant) tourne dans sa propre tâche.

### Ce qui reste à faire

- Fonctions des locomotives dans Rocrail : Rocrail lit les CV 25 à 70, qui ne correspondent pas à l'organisation mfx des décodeurs ; voir ce que fait la MS2.
- Bruit des moteurs avec le comparateur à 1 MΩ : à vérifier pendant une lecture.
- Écriture des CV.
- MS2 : demande « langver » (version du fichier de langue) sans réponse ; canaux de mesure (courant, tension, température) comme la Gleisbox.
- Réponses à Rocrail (surcharge).
- Circuit imprimé pour le capteur de retour.

### Matériel requis

- **ESP32** : microcontrôleur principal assurant la gestion des communications et du contrôle.
- **Pont en H** (par exemple L293D ou équivalent) : pour la commande de la puissance des rails.
- **Alimentation** : adaptée à la tension requise par les rails Märklin (environ 18 V).

La Box de Locoduino convient parfaitement et apporte une base matérielle complète et éprouvée : https://forum.locoduino.org/index.php?topic=1618.msg20062#msg20062

<img src="include/_DSC1639.jpg" alt="La Box de Locoduino" width="1000">

Voir sur YouTube : https://youtu.be/kIXx-TSOVpQ?si=jwideeNshVRPlX4l

#### Carte proto 2 (KiCad, novembre 2026)

Les broches de la carte sont dans `src/Board.h`. L'environnement par défaut (`esp32dev`) garde celles du prototype actuel ; l'environnement `proto2` prend celles de la carte proto 2 : `pio run -e proto2 -t upload`.

| Fonction | GPIO | Remarque |
|---|---|---|
| IN1 / IN2 du L6203 | 19 / 18 | par les portes ET du SN74HCT08N |
| ENABLE du L6203 | 13 | par R20, forcé à 0 par la protection matérielle |
| Mesure du courant | 36 | shunt 0,11 Ω (R10 // R11), R14 + C1 ; 253 mV/A et seuil 3 A à étalonner ; protection matérielle à 4,06 A |
| Retour mfx (comparateur) | 32 | |
| Bus CAN RX / TX | 4 / 5 | |
| Coupure RailCom (CUTOUT_GATE) | 14 | 0 = les deux demi-ponts à la masse |
| Réarmement de la protection (TRK_RST) | 23 | CLR de la bascule 74HC74 |
| Défaut de surintensité (FAULT) | 39 | 1 = bascule verrouillée |
| Oscilloscope | 16 | (25 est le PS du S88 sur cette carte) |

**Protection matérielle** : au-delà de 4,1 A, le LM393 verrouille la bascule, qui met ENABLE à 0 en quelques µs sans le logiciel. La centrale lit FAULT toutes les ms et passe la voie en surcharge, comme pour la mesure logicielle : la voie reste coupée jusqu'au prochain Go, qui remet la bascule à zéro (impulsion basse sur TRK_RST) puis l'arme. Commande série `P` : état de la protection.

**Coupure RailCom** (RCN-217, `src/RailCom.h`) : après chaque paquet DCC, les deux demi-ponts passent à la masse de 29 à 470 µs après la fin du bit de fin, pour que les décodeurs puissent répondre. Le signal laisse la place (le préambule perd 4 bits), et la coupure est calée sur le front réel du bit de fin (interruption sur IN1) et un temporisateur matériel. Désactivée par défaut : le DCC reste celui de la Gleisbox. Commande série `W` pour l'activer, `U<µs>` pour régler la compensation des latences. **À vérifier à l'oscilloscope** sur la carte : la coupure doit commencer 26 à 32 µs après le dernier front du paquet.

**Link S88 (L88, 60883)** (`src/LinkS88.h`, `lib/L88Desc`), sur la prise mini-DIN 7 J9 (CAN, masse et **18 à 19 V continu** sur la broche 1, la tension de l'alimentation de la centrale, comme sur un réseau Märklin ; le sélecteur 5 V / 12 V du L88 ne concerne que l'alimentation de ses modules S88, qu'il produit lui-même ; la masse de son premier module S88 va au rail 0). Sans CS2/CS3, le L88 attend un maître : la centrale joue ce rôle. Elle le cherche toutes les 3 s (requête bootloader et ping), le réveille s'il dort, lui donne son identifiant, puis, **5 s après sa première réponse**, lit la description de ses réglages, que le L88 fournit lui-même (commande 0x1D) : chaque description est lue **deux fois** et gardée seulement si les deux copies sont identiques. Juste après sa mise sous tension, le L88 répond déjà au ping mais envoie ses descriptions en retard, plusieurs fois, et a renvoyé une fois une valeur fausse (essais au banc avec Railuino). Les réglages gardés par la centrale (`/config/l88.json`) qui diffèrent sont ensuite renvoyés : un L88 remplacé ou réinitialisé les retrouve. Ses contacts arrivent en événements S88 (commande 0x11), transmis à Rocrail comme toute trame du bus. **Page web** : tous les réglages, construits à partir des descriptions (nombre de modules par bus, cycles, temps de bit, clavier…), l'identifiant de ses contacts (par défaut le dernier octet de son UID), l'état des contacts et les derniers événements. Commande série `K` : état et réglages ; `K1,0,1,10` : 1 module sur le bus 1, aucun sur le bus 2, 1 sur le bus 3, cycle de 10 ms.

### Réglages par le navigateur

La centrale sert une page de réglages sur **http://192.168.1.210/** (port 80, le même WiFi que Rocrail ; `src/WebUi.h`). La page est écrite dans `web/` (`index.html`, `style.css`, `app.js`) ; à chaque compilation, `tools/embed_web.py` la compresse et l'intègre au programme (`src/WebAssets.h`, généré) : un seul téléversement, la page correspond toujours au programme, et LittleFS ne garde que les réglages. Elle passe par une petite API JSON (`/api/l88`, `/api/centrale`, `/api/network`, `/api/scan`, `/api/files`, `/api/config?name=`). Elle appelle les mêmes fonctions que la console série. Première rubrique : le Link S88 ; RailCom, la protection, le courant et les locomotives suivront sur le même modèle.

Les réglages sont enregistrés dans **LittleFS**, un fichier JSON par sujet dans `/config` (`src/ConfigStore.h`) : écriture dans un fichier temporaire puis renommage, numéro de version dans chaque fichier. La page liste les fichiers et permet de les télécharger (sauvegarde). Ce que la NVS contenait déjà (locomotives, compteur mfx) y reste.

**Table de partitions** (`partitions.csv`) : deux emplacements de programme de 1,56 Mo et 768 Ko de LittleFS, au lieu des 1,25 Mo de la table par défaut (programme déjà à 81 %). La NVS garde sa place, donc son contenu. **Le premier téléversement après ce changement doit se faire par USB** ; LittleFS est formaté au premier démarrage.

### Retour d'information

Un capteur sur un fil de voie permet aux décodeurs de répondre à la centrale. Il sert à l'**inscription des décodeurs**, reproduite d'après des relevés d'une MS2 et d'une Gleisbox Märklin au renifleur (voie et bus CAN). Comme dans le couple MS2 + Gleisbox, les rôles sont partagés : **la centrale fait le travail de la Gleisbox, et Rocrail celui de la MS2** (le maître, qui choisit les adresses et tient la liste des locomotives).

- **Recherche**, par la centrale : toutes les 2 s, elle cherche les décodeurs mfx qui ne sont pas encore inscrits et lit leur UID bit par bit, comme la Gleisbox (chaque bit est d'abord demandé à 1, puis à 0 sans réponse ; 150 ms de pause après une réponse). L'UID trouvé est **signalé au maître** (commande CAN 0x01, réponse).
- **Attribution de l'adresse** (« bind »), sur ordre du maître (0x02) : envoyée 4 fois à 43 ms d'intervalle, chacune suivie de deux synchronisations et d'un maintien de la voie de 1,6 ms, comme la Gleisbox. Rocrail choisit l'adresse (les 12 bits de poids faible de l'UID : 404 pour l'UID FFE9B194) ; les adresses vont de 1 à 16383.
- **Interrogation** (0x03) et **lecture de CV** (0x07) sur ordre du maître : Rocrail lit ainsi le nom du décodeur et les CV 2 à 70, puis demande une interrogation, dont la réponse lui fait créer la locomotive. Une interrogation avec l'UID 0 fait oublier son adresse au décodeur (suppression, comme la MS2).
- **Fin de l'inscription** : avec la 040 DE, la Serie 150X et la 150 X 1518, Rocrail ne demande jamais cette dernière interrogation (Rocrail 26.10.25, novembre 2026) et la locomotive n'apparaît pas dans sa liste ; avec la 241 A, il la demande toujours. La raison est dans Rocrail, dont le code n'est pas public. Quand le maître a inscrit et lu un décodeur puis ne demande plus rien pendant 8 s, la centrale l'interroge elle-même et envoie la réponse au maître, comme s'il l'avait demandée : Rocrail crée alors la locomotive (ou retrouve celle de même adresse).
- **Présence** : la centrale interroge aussi chaque locomotive connue à tour de rôle, entre deux recherches : un décodeur qui n'est plus interrogé pendant 5 à 10 minutes se réinscrit (Krauss, § 4.3). Une locomotive qui ne répond pas 3 fois de suite est considérée hors de la voie et n'est plus interrogée qu'une fois par minute.
- **Ordres de conduite** : comme une Gleisbox, la centrale transmet sur la voie les ordres du maître pour toute adresse mfx, même celle d'une locomotive inscrite lors d'une autre séance.

Face à Rocrail, la centrale se présente comme une Gleisbox : réponse au ping (version 1.47, type 0011, comme la Gleisbox relevée), description de l'appareil (commande 0x1D), identifiant (0x0C), accusé des commandes système (Go, Stop, protocoles de voie, compteur de réinscription).

Le capteur (schéma ci-dessous) :

- **T1** : tore en poudre de fer Micrometals T50-26B. Le fil de voie OUT1 le traverse une fois (un seul des deux fils). Secondaire : 52 spires de fil émaillé soudable 0,20 mm (L ≈ 118 µH).
- **Circuit accordé** sur environ 53 kHz, la porteuse de la réponse des décodeurs : 68 nF + 6,8 nF (polypropylène) et 150 Ω en parallèle sur le secondaire. Son point bas est à VREF = 1,65 V (pont 10 kΩ / 10 kΩ découplé par 1 µF).
- **Comparateur** MCP6541 (DIP-8, 3,3 V) avec une hystérésis d'environ ±16 mV (10 kΩ et **1 MΩ**). Sa sortie va sur **GPIO 26** (`FEEDBACK_PIN` dans `src/main.cpp`).
  *Première valeur : 330 kΩ (±50 mV). Avec 330 kΩ, une réponse faible est perdue dès qu'une deuxième loco est sur la voie (probablement parce que ses condensateurs d'entrée fournissent une partie du courant de la réponse, qui ne passe plus par le tore) : la 241 A ne se lisait plus en présence de la 150 Y. Avec 1 MΩ (essayé avec 3 × 330 kΩ en série), elle se lit sans erreur, et le bruit reste nul quand aucun décodeur ne répond.*

Le +3,3 V et la masse sont ceux de l'ESP32 ; le tore isole le capteur de la voie.

[![Capteur de retour](https://github.com/BOBILLEChristophe/MFX-Track-Station/raw/main/include/capteur_retour.png)](/BOBILLEChristophe/MFX-Track-Station/blob/main/include/capteur_retour.png)

**Retour 1 bit** (`Feedback::ask()`) : après une commande qui attend une réponse (recherche, vérification), la centrale insère sa propre trame (UID de la centrale, compteur), envoie deux synchronisations et les bits 0011, puis maintient la voie à niveau constant pendant deux fenêtres de 6,0 ms, comme la MS2. Un décodeur répond « oui » dans la première en consommant un courant à 52,6 kHz ; la seconde sert de référence pour le bruit. L'ESP32 compte, dans chaque fenêtre, les intervalles d'une période de porteuse (17 à 21 µs) entre deux fronts montants du comparateur (`src/Feedback.cpp`) : une réponse en donne environ 300, le bruit d'un moteur presque aucun, car ses fronts arrivent à intervalles aléatoires. La centrale conclut à une réponse au-delà de 150, avec au moins 120 de plus que dans la fenêtre de référence, ou quand une longue suite d'intervalles réguliers (au moins 15 à la suite) dépasse nettement le bruit. Une question de recherche sans réponse est reposée jusqu'à 4 fois, à 70 ms d'intervalle ; une vérification n'est pas comptée comme un échec quand la fenêtre de référence est elle-même bruyante.

**Pause après chaque trame, comme la Gleisbox** : après chaque trame, la centrale laisse la voie au repos 1,5 ms (une synchronisation, puis aucun changement), comme la Gleisbox le fait presque partout (relevé au renifleur avec une MS2 : 1667 pauses en 30 s). Sans ce repos, les décodeurs Märklin de la 150 Y 17 et de la 241 A ne répondaient pas à 10 à 15 % des questions (recherche, vérification) ; avec lui, à toutes (400 sur 400, scénario `Y`).

**Fin de la demande, comme la Gleisbox** (relevé au renifleur avec une MS2, novembre 2026) : la fenêtre de réponse est toujours au même niveau de la voie, et les bits 0011 sont **toujours suivis d'une transition**. Quand ils finissent à l'autre niveau, une seule bascule suffit ; quand ils finissent déjà au niveau de la fenêtre, la centrale ajoute une courte impulsion à l'autre niveau. Les deux comptent : la 150 X 1518 et la locomotive de l’adresse 1025 ne répondent qu'avec la fenêtre au bon niveau, la 040 DE (décodeur ESU récent) ne répond que si une transition suit les bits 0011 (sans elle, sa recherche s'arrêtait au 8ᵉ bit et elle ne s'inscrivait jamais). L'impulsion dure environ 2 µs sur la Gleisbox, mais notre pont en H la reproduit mal : avec 2 µs la 040 ne répondait qu'à 29 vérifications sur 47, avec 5, 10 ou 25 µs à toutes. Elle dure donc 10 µs (`MfxSignal::pulseUs`).

**Lecture des CV** (`Feedback::readCV()`) : la centrale envoie la commande de lecture (`111 000`, numéro de CV, index, nombre d'octets : 1, 2, 4 ou 8), puis une longue pause rythmée par de courtes impulsions (23 toutes les 912 µs, puis toutes les 456 µs). Le décodeur répond pendant toute la pause en inversant la phase de sa porteuse : une inversion à chaque période de 912 µs, et une de plus au milieu pour un bit à 0. L'ESP32 horodate chaque front du comparateur ; `lib/MfxDemod` retrouve les inversions de phase, les bits, les octets, et vérifie la somme de contrôle. Le format a été relevé sur une Gleisbox Märklin et les tests unitaires décodent ces réponses réelles. Au premier allumage de la voie, la centrale lit la configuration de chaque locomotive déclarée (`lib/MfxConfig`, comme la MS2 : table des blocs, nom, fabricant, symboles des fonctions F0 à F15, accélération, freinage, Vmin, Vmax, vitesse du tachymètre) et l'affiche sur le moniteur série ; elle le fait aussi pour chaque nouveau décodeur trouvé. Selon le décodeur, 40 à 70 lectures de 2 octets (comme la MS2), 15 à 50 s par locomotive : la centrale attend 250 ms entre deux lectures, comme la MS2 avec un décodeur ESU. La configuration n'est lue que locomotive arrêtée (le bruit du moteur gênerait la lecture) ; une locomotive qui roule est lue plus tard.

Réponse de la Serie 150X à une lecture de CV, vue à l'oscilloscope (Rigol DS1000Z). En jaune, la sortie du comparateur (GPIO 26) : la porteuse du décodeur, mise en forme. En bleu, GPIO 25 (`Feedback::setScope()`) : haut pendant que l'ESP32 enregistre les fronts.

<img src="include/oscillo_porteuse.jpg" alt="Porteuse de la réponse mesurée aux curseurs : 19,00 µs, 52,63 kHz" width="800">

À 5 µs/div, mesurée aux curseurs : la porteuse a une période de 19,00 µs, soit 52,63 kHz, et une amplitude de 0 à 3,3 V en sortie du comparateur.

<img src="include/oscillo_sauts_de_phase.jpg" alt="Saut de phase au milieu de l'écran, 50 µs/div" width="800">

À 50 µs/div : la fréquence ne change pas, l'information est dans les sauts de phase. Au milieu de l'écran, un créneau plus long décale toute la suite d'une demi-période : c'est un saut de phase. Le décodeur en fait un à chaque limite de bit (toutes les 912 µs), et un de plus au milieu d'un bit à 0.

**Décodeurs essayés** :

| Locomotive | Décodeur | Inscription automatique | Lecture de la configuration |
|---|---|---|---|
| Serie 150X | ESU, première génération (produit `0200000E`) | oui | oui : 60 lectures sans erreur, y compris avec une autre loco en marche sur la voie |
| S. 150 X 1518 | ESU (produit `02000022`) | oui | oui |
| 150 Y 17 | Märklin (produit `0004068B`) | oui | oui : 63 lectures sans erreur |
| 241 A 004 EST | Märklin (produit `00054D47`) | oui, du premier coup | oui : 66 lectures sans erreur |
| 040 DE | ESU récent (produit `020000DA`), avec réserve d'énergie | non : elle manque des questions | partielle : elle se pilote, mais ne répond qu'une fois sur deux environ |

**Commandes du moniteur série** (une lettre, puis Entrée) :

- `L` : liste des locomotives connues de la centrale (adresse, UID, nom).
- `D` suivi de l'adresse (par exemple `D404`) : la centrale envoie à cette adresse une interrogation avec l'UID 0, qui fait oublier son adresse au décodeur (même si la centrale ne la connaît pas), puis l'oublie à son tour. Si la locomotive est sur la voie, elle se réinscrit aussitôt et Rocrail l'inscrit de nouveau. Un décodeur qui n'a pas entendu cet ordre (voie coupée, locomotive absente) garderait son adresse et ne répondrait plus à la recherche : la centrale garde donc la liste des locomotives supprimées (mémoire NVS) et, toutes les 30 s, demande à chaque adresse si son décodeur est encore là ; s'il répond, l'ordre d'oubli est renvoyé. La même chose vaut pour une suppression demandée par le maître.
- `C` : relecture de la configuration de toutes les locomotives ; `C224` : de la seule locomotive 224 (quelques minutes, la fin est affichée).
- `E` : effacement de toutes les locomotives en mémoire ; le compteur de réinscription est augmenté et la centrale redémarre.
- `R` : réinscription de tous les décodeurs. Le compteur de réinscription est augmenté (et gardé en mémoire), puis la centrale redémarre ; faites ensuite le Go dans Rocrail. Seules les locomotives **posées sur la voie** à ce moment se réinscrivent, une par une (environ 45 s chacune avec la lecture de Rocrail). Un compteur envoyé par le maître (commande système 0x09, comme la MS2) est aussi pris en compte.
- `V` : vérification de chaque locomotive (« décodeur de l'adresse 5, ton UID est-il FFFEBF74 ? »), avec le compte d'intervalles réguliers de chaque fenêtre.
- `?` : aide.

Banc de test du retour (pour mettre au point la détection, deux locomotives au plus sur la voie, arrêtées) : `M224,50` pose 50 questions de vérification à l'adresse 224 et affiche, pour chacune, les comptes des deux fenêtres, la fin de la demande (`flip` : une bascule, `pulse` : l'impulsion, `none`) et un bilan ; `N224,5` lit 5 fois le nom ; `S<UID>,n,pause` pose n questions de recherche avec l'UID complet ; `T<UID>` pose les questions de recherche de chaque longueur, de 0 à 32 bits ; `A` coupe ou remet l'impulsion après 0011 ; `I<µs>` change sa durée ; `F<µs>` le délai de la bascule (`F0` : aucune).

**Traces et oscilloscope** (`src/main.cpp`) : `Feedback::setTrace(cv, search)` affiche une ligne par lecture de CV et/ou par requête 1 bit de la découverte. `Feedback::setScope(GPIO_NUM_25, mode, adresse)` fait passer GPIO 25 au niveau haut pendant les fenêtres du retour 1 bit (`ONE_BIT`), pendant la réponse à une lecture de CV (`DATA`), ou les deux (`BOTH`), pour déclencher un oscilloscope ; `SCOPE_OFF` laisse la broche libre.

**Liste des locos pour Rocrail** (`lib/Cs2Config`) : comme une CS2, la centrale répond à la demande « loks » de Rocrail (commande 0x20) par le fichier `lokomotive.cs2` (commande 0x21) : nom, adresse, UID mfx et, quand la configuration a été lue dans le décodeur, accélération, freinage, Vmin, Vmax, tachymètre et type de chaque fonction. Le format du flux (taille, données zlib, CRC CCITT) est celui de `can2lan` du projet railroad de Gerhard Bertelsmann. La centrale répond aussi au ping de Rocrail comme une CS2.

### Compilation

Le projet se compile avec PlatformIO. La plateforme est figée dans `platformio.ini` : pioarduino 55.03.312-1, core Arduino 3.3.12 (ESP-IDF 5.5), avec les pilotes RMT et PCNT d'ESP-IDF 5. La plateforme officielle `espressif32` s'arrête au core 2.0.17 ; la version 0.12.0 est la dernière pour ce core (`espressif32@6.9.0`). La première compilation télécharge la plateforme (environ 1 Go).

### Configuration du WiFi

Le réseau se règle sur la page web, rubrique **« Réseau WiFi »** (`src/WifiSetup.h`) :
- nom (SSID) et mot de passe du réseau, avec un bouton qui cherche les réseaux autour ;
- adresse fixe (`192.168.1.210` par défaut) ou automatique (DHCP), passerelle et masque ;
- nom sur le réseau, pour ouvrir la page à l'adresse `http://mfx-track-station.local/` ;
- mot de passe du point d'accès.

Les réglages sont enregistrés dans `/config/network.json`, puis la centrale redémarre. Le mot de passe du WiFi n'est jamais renvoyé par la page, ni par le téléchargement des fichiers de configuration.

**Point d'accès de secours.** Si la centrale ne trouve pas le réseau en 15 s au démarrage, ou le perd 30 s pendant le fonctionnement, elle ouvre son propre point d'accès **« MFX-Track-Station-XXXX »** (XXXX : fin de son UID), mot de passe **`mfxtrack`**. Connectez-y un téléphone ou un ordinateur, puis ouvrez **http://192.168.4.1/** pour régler le réseau. Pendant ce temps, la centrale réessaie le réseau de la maison toutes les 2 minutes. Si un appareil est connecté au point d'accès, elle fait d'abord une courte recherche des réseaux (2 s environ) et ne réessaie que si celui de la maison est revenu : un ordinateur qui s'est connecté tout seul au point d'accès (il le connaît d'une visite précédente) ne la bloque plus. Une fois le réseau retrouvé, le point d'accès se ferme, et la page est de nouveau sur `http://mfx-track-station.local/`. La voie, la MS2 sur le bus CAN et le L88 fonctionnent sans réseau ; Rocrail peut aussi se connecter au point d'accès (192.168.4.1, port 15731). Commande série `J` : état du WiFi et du point d'accès.

**`src/secrets.h`** devient facultatif. Une copie de `src/secrets.h.example` avec le nom et le mot de passe de votre réseau sert tant qu'aucun réseau n'est réglé sur la page. Ce fichier est ignoré par Git : votre mot de passe ne part jamais sur GitHub. Sans lui, la centrale démarre directement sur son point d'accès.

### Pour ajouter vos propres locomotives

Avec le capteur de retour, il suffit de poser la locomotive sur la voie (voir « Retour d'information ») : elle est inscrite et gardée en mémoire automatiquement.

Sans capteur, chaque locomotive est déclarée dans `src/main.cpp` avec une adresse (unique) et l'UID mfx de son décodeur :

```cpp
loco[2] = Loco::createLoco(5, "150 X 5", 0xFF, 0xE9, 0xB1, 0x94);
```

L'UID se lit par exemple avec une MS2 et l'exemple `MfxObserver` de [Railuino](https://github.com/BOBILLEChristophe/Railuino).

<img src="include/ajout_locomotives.png" alt="Ajout de locomotives" width="1000">

### Utilisation avec Rocrail

1. Déclarez une centrale **MBUS** (Märklin CAN, sous-bibliothèque TCP), avec l'adresse IP de la centrale et le port **15731**.
2. Dans l'onglet **Options**, cochez **Master** : Rocrail joue alors le rôle de la MS2, donne les adresses et crée les locomotives. Redémarrez Rocrail.
3. Cliquez sur **Go** pour mettre la voie sous tension, puis posez les locomotives : chacune apparaît dans la liste de Rocrail, avec son nom lu dans le décodeur. **Attention** : une locomotive créée ainsi n'est que provisoire pour Rocrail (26.10.25) ; enregistrer le plan ne suffit pas, elle disparaît à la fermeture de Rocrail. Ouvrez ses propriétés, complétez-les si besoin, puis validez (**OK**) : elle est alors gardée dans le plan. Rocrail laisse son champ UID à 0 ; l'UID mfx peut y être reporté, **en décimal** (Rocrail ne garde pas une valeur hexadécimale) : F9E610E0 s'écrit 4192604384. Le moniteur série affiche les UID en hexadécimal (commande `L`). Le bouton **Bind** de cette fenêtre n'est pas nécessaire : la centrale et le décodeur gardent l'adresse.

### Bus CAN et MS2

La centrale a le bus CAN Märklin (250 kbit/s, identifiants de 29 bits) de la Box : RX sur GPIO 4, TX sur GPIO 5, avec un transceiver CAN 3,3 V. La bibliothèque est ACAN_ESP32 de Pierre Molinaro, version 3.0.3 (pour le cœur Arduino 3 ; 1.1.2 avec le cœur 2.0). Une **MS2** se branche sur ce bus comme sur une Gleisbox, et **pilote la centrale en esclave** pendant que Rocrail reste le maître.

**Passerelle, comme une CS2.** Chaque trame de Rocrail est recopiée sur le bus, chaque trame du bus est transmise à Rocrail. La centrale exécute les ordres venus de l'un ou de l'autre (vitesse, sens, fonctions, arrêt d'urgence d'une locomotive, Stop et Go) et y répond comme une Gleisbox : un ordre est confirmé (mêmes octets, bit de réponse), une question reçoit l'état de la locomotive. Rocrail suit donc ce qui est fait sur la MS2 (curseur de vitesse, fonctions), et inversement.

**La MS2 suit une « Central Station ».** Rocrail se présente au ping comme une MS2 d'UID 0 ; la MS2 réclame alors sans fin sa configuration (« ms2-conf ») et n'affiche aucune locomotive. La centrale fait donc ce que fait le serveur MäCAN quand il est maître :

- toutes les 10 s, elle envoie un ping sur le bus et la réponse d'une interface de CS2 (type FFFF) ; la réponse de Rocrail au ping ne va plus sur le bus ;
- elle répond elle-même aux demandes de la MS2 : « loknamen » (la liste des noms) et « lokinfo » (la fiche d'une locomotive : adresse, UID, vitesse, sens, fonctions F0 à F15 et leurs icônes) ; les réponses de Rocrail à la MS2 restent hors du bus, pour qu'il n'y en ait qu'une.

Sur la MS2, on choisit une locomotive dans la liste et on la charge (la MS2 ne les charge pas d'elle-même). Les locomotives proposées sont celles que Rocrail a inscrites, avec le **nom lu dans le décodeur** (la centrale garde le nom quand Rocrail le lit). Les **icônes des fonctions** demandent la configuration du décodeur : commande `C` du moniteur série, locomotives sur la voie ; sans elle, F1 à F15 apparaissent avec le symbole générique « Fn ».

**Ce qu'il faut savoir :**

- Démarrez la centrale et Rocrail **avant** de brancher la MS2 : elle doit voir la Central Station dès son démarrage.
- La MS2 s'alimente par sa Gleisbox ; une vraie Gleisbox sur le bus exécute aussi les ordres de Rocrail (inscriptions, lectures) et y répond, parfois en même temps que la centrale. Pour les inscriptions, il vaut mieux qu'elle ne soit pas sur le bus ; sa sortie voie ne doit pas être reliée aux rails de la centrale.
- Le journal série affiche chaque trame reçue du bus (lignes `CAN:`, sans les pings) et chaque appareil qui répond au ping ; `Message::setBusTrace(false)` les supprime. `Message::setSimulateGui(false)` et `Message::setAnswerMs2Conf(false)` rendent la main à Rocrail.
- Avec Ethernet, `Ethernet.init(5)` prend aussi la GPIO 5 : il faut déplacer l'une des deux broches.

### UID et hash de la centrale

La centrale a une **UID** de 32 bits. Elle l'envoie en permanence aux décodeurs mfx avec le compteur de réinscription (Krauss 3.2.6), et la donne en réponse au ping de Rocrail. Ses trames CAN portent un **hash** calculé à partir de cette UID (protocole CAN de la CS2, § 1.2.4).

**Choix de l'UID au démarrage** (`src/Centrale.h`), dans cet ordre :

1. l'UID enregistrée dans la NVS (espace `centrale`, clé `uid`) ;
2. sinon, si des locomotives sont déjà enregistrées (espace `locos`), l'ancienne UID `476BB7DC`, écrite dans le programme jusqu'ici : les locomotives restent inscrites ;
3. sinon, `47` suivi des 3 derniers octets de l'**adresse MAC** : une UID différente par carte, sans réglage. Les 3 premiers octets de la MAC identifient le fabricant (Espressif) et sont les mêmes partout.

L'UID trouvée est ensuite enregistrée. Le préfixe `47` (« G ») est celui des UID de Gleisbox. Les UID `00000000` à `0000FFFF` (identifiants des locomotives et des accessoires) et `FFFFFFFF` (non initialisée) sont refusées.

**Hash.** Les 16 bits de poids fort XOR les 16 bits de poids faible de l'UID, avec les bits 7 à 9 à `110`. C'est la formule des appareils Märklin, vérifiée sur les réponses au ping d'un Link S88 (UID `53385727`, hash `231F`) et d'une passerelle S88 (`43420000`, `1B42`). Chaque trame reçue du bus ou de Rocrail est contrôlée : si un autre appareil utilise notre hash, la centrale en choisit un autre et le signale (`CAN: hash ... used by another device`). L'UID, elle, ne change pas. Cette vérification ignore :

- les flux, dont le champ hash contient un numéro de paquet ou le hash du destinataire (0x1B, 0x1D, 0x21) ;
- les réponses de Rocrail, qui peut renvoyer une demande avec le hash du demandeur.

Les trames vers le Link S88 portent aussi le hash de la centrale (le L88 répond à n'importe quel hash, vérifié au banc avec Railuino).

**Changer l'UID** (une carte neuve, ou une carte qui remplace une autre et doit reprendre son UID) : commande série `Z` (UID, origine, hash, UID de l'adresse MAC), `ZMAC` (UID de l'adresse MAC), `Z47A1B2C3` (cette UID), ou rubrique « Identité sur le bus CAN » de la page web (`GET/POST /api/centrale`). La centrale redémarre alors, et **tous les décodeurs se réinscrivent**, souvent avec de nouvelles adresses.

Deux cartes qui ont gardé l'ancienne UID `476BB7DC` ont la même identité : une loco qui passe de l'une à l'autre avec le même compteur croit être déjà inscrite. Sur une carte qui a peu de locomotives, `ZMAC` lui donne sa propre UID.

### Contribution

Les contributions sont les bienvenues ! Si vous souhaitez participer, veuillez ouvrir une **issue** ou soumettre une **pull request**.

### Licence et remerciements

Ce projet est distribué sous licence AGPL-3.0 (voir `LICENSE`).

Un grand merci à Stefan Krauss, qui a réalisé un travail colossal sur le protocole mfx : http://www.skrauss.de/modellbahn/Schienenformat.pdf

Ce projet est aussi basé sur un travail de Gérald Litzistorf, qui peut être consulté ici : https://gelit.ch/Train/DirectMFX.ino et https://gelit.ch/Train/MFX.pdf

### Marques

mfx® est une marque déposée de Gebr. Märklin & Cie GmbH. Ce projet est indépendant : il n'est ni affilié à Märklin, ni approuvé ou soutenu par Märklin.

*mfx® is a registered trademark of Gebr. Märklin & Cie GmbH. This project is independent and is not affiliated with, endorsed or sponsored by Märklin.*
