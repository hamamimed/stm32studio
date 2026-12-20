# STM32 Studio — 32F746GDISCOVERY

Studio de programmation par blocs (logique + écran tactile + audio) pour la carte
**STM32F746G-DISCO**, et son firmware interpréteur.

```
studio/stm32studio-pc_v35.html   éditeur (Chrome ou Edge sur PC)
firmware/                       firmware C HAL + LVGL v9 (compilé par GitHub Actions)
```

## 1. Flasher le firmware (deux fichiers)

Depuis le firmware 4.9, le firmware est réparti : la flash interne (768 Ko) garde le démarrage, les pilotes,
le réseau et l'interpréteur ; LVGL, les médias et le studio intégré s'exécutent depuis la flash QSPI.

1. Onglet **Actions** → dernier build vert → télécharger `stm32studio-fw` (ou la page **Releases**) :
   il contient `stm32studio-fw.bin` et `stm32studio-qspi.bin`, **du même build**.
2. Copier `stm32studio-qspi.bin` à la racine de la **microSD** (ou d'une clé USB) de la carte.
3. Brancher la carte par l'USB du ST-Link (**CN14**) et copier `stm32studio-fw.bin` sur le lecteur `DIS_F746NG`.

Au démarrage, la carte trouve `stm32studio-qspi*.bin` (le nom peut porter un numéro de version), l'installe dans
les 2 derniers Mo de la flash QSPI (≈ 20 s, barre de progression à l'écran) puis redémarre. Le disque **1:**
(14 Mo) n'est pas touché. Sans la partie QSPI, la carte démarre sans écran graphique : réseau, explorateur,
page `http://IP/` pour envoyer le fichier, ou commande `@FW2 <fichier>`.

> `make SPLIT=0` produit l'ancien firmware en un seul fichier, mais il ne contient plus toute l'appli `geo`.

En cas de plantage au démarrage de l'interface, la carte redémarre en **mode sans échec** (réseau, explorateur,
console) et affiche en jaune la cause et l'adresse du plantage.

## 2. Utiliser le studio

**Par Ethernet (recommandé)** : la carte sert la page du studio — la version installée dans la flash QSPI (`1:/www/index.html.gz`, bouton « 🌐 Studio de la carte » de l'explorateur) ou, à défaut, celle intégrée au firmware. Branche le câble RJ45,
lis l'adresse IP en haut à droite de l'écran, puis ouvre `http://<IP de la carte>/` dans Chrome ou Edge.
Tout passe alors par le réseau : téléversement, debug live, console, constantes, explorateur microSD,
capture audio — sans câble USB. (Web Serial n'est pas disponible sur une page http : c'est normal.)

**Par USB** :

1. Ouvrir `studio/stm32studio-pc_v35.html` dans Chrome ou Edge.
2. Dessiner le schéma (onglet Logique) et l'écran (onglet Écran 480×272). ▶ Simuler pour tester sur le PC.
3. 🔌 **Connecter USB** → choisir « STLink Virtual COM Port ».
4. ⬆ **Téléverser** : le programme est envoyé, enregistré en flash et lancé tout de suite.
   Il redémarre tout seul à la mise sous tension.
5. **Debug live** affiche les valeurs de la carte sur les fils ; une Constante se modifie en direct.

## Applications sur la carte (menu)

Bouton **📲 Applis carte** du studio : installe dans `1:/apps` dix-huit programmes et peut mettre le Menu
(grille de 17 boutons) comme programme de démarrage : `menu`, `voiture`, `chrono`, `conso`, `trajets`, `mp3`, `radio`,
`video`, `photos`, `dicta`, `horloge`, `calc`, `oscillo`, `dessin`, `snake`, `morpion`, `briques`, `demo`.
Chaque application a un bouton **Menu** ; le bloc *Aller au programme* (catégorie Programmes) passe d'un programme
à l'autre sans réécrire la flash interne, et la musique continue de jouer. Commande console : `@LOAD 1:/apps/calc.stp`.

### Applications intégrées au firmware (élément d'écran « Application », firmware 3.3)

Un seul élément par écran (480×240 sous la barre de titre). Texte = nom de l'appli (+ réglages), Valeur = liaison
OBD des applis voiture (0 CAN, 1 WiFi par l'Ethernet, 2 pont ESP8266).

| Nom | Application |
|---|---|
| `chrono` | 0-100 km/h (s'arme à l'arrêt, temps 0-50 / 0-80, distance) et 100-0 km/h avec distance de freinage ; temps interpolés entre deux mesures OBD ; records dans `0:/chrono.txt` |
| `conso` | consommation instantanée (L/100 km, L/h à l'arrêt), moyenne, litres et coût du trajet ; débitmètre d'air (PID 10) ou pression + régime ; réglages `conso cyl=1.4 prix=2.525` |
| `trajets` | journal automatique : tout trajet moteur tournant est suivi (même sans l'appli à l'écran, dès qu'une appli ou le tableau de bord interroge l'OBD), sauvé toutes les 30 s, ajouté à `0:/trajets.csv` au démarrage suivant (date;heure;durée;km;moyenne;max;eau max) |
| `photos` | visionneuse JPEG (microSD + clé USB, 3 niveaux, 240 photos), toucher gauche/droite, diaporama 5 s |
| `dicta` | dictaphone : micros → WAV 8 kHz 16 bits dans `0:/Dictaphone`, liste et écoute |
| `radio` | radio Internet : flux MP3 en http (redirections suivies, pas de https ni d'AAC), liste `0:/radios.txt` (`Nom|http://…`) |
| `horloge` | heure (NTP par l'Ethernet, ou heure du PC envoyée par le studio : `@T <epoch>`), chronomètre avec tours, minuteur avec sonnerie |
| `dessin` | dessin au doigt, 8 couleurs, 3 tailles, enregistrement BMP dans `0:/Dessins` |
| `snake`, `morpion`, `briques` | jeux tactiles (le morpion joue contre la carte) |
| `geo` | Cercle et triangles (firmware 4.9) : figure à gauche, formules à droite ; toucher une formule la colore en rouge sur la figure ; points rouges à glisser au doigt ; **Saisir** ouvre un clavier ; **Animer** sur les onglets animés. 10 onglets : Cercle, Triangle, Trigo, Théorèmes (8, animés), Courbes (f, g, h tapées, zoom et déplacement au doigt, tangente, zéros, extremums, dérivée), Intégrale (rectangles / trapèzes animés), Piston/vérin, Électricité (courant, câble selon les tableaux CEI, disjoncteur, contacteur, relais, condensateurs), Forces (chute, plan incliné, tir, gravitation, force G, animés), Probabilités (dés, pièces, urne, arbre, loi normale, dénombrement, coffre à code, avec simulation). État dans `0:/geo.cfg`. Dans le simulateur du studio, la page HTML d'origine s'affiche. Formules vérifiées contre la page HTML d'origine : `firmware/tools/geo_test` |
| `cercle` `triangle` `trigo` `theoremes` `courbes` `integrale` `piston` `elec` `forces` `probas` | un seul onglet de `geo`, sans menu des onglets, à **n'importe quelle taille** : dans l'éditeur d'écran, bouton **+ Géométrie** puis choisir l'onglet et redimensionner. Liste des formules à droite à partir de 300 px de large (en petit sous 420 px), figure seule en dessous ; Saisir s'ouvre alors en plein écran. Le bloc **Valeur de géométrie** (catégorie Formules) donne le nombre affiché par la formule touchée (n = 0) ou par la ligne n, et le nombre de lignes. Menu de la carte (📲 Applis carte) : groupe Géométrie de 12 boutons (geo complète, les 10 onglets, Chute libre) |
| Appli « Chute libre » (Exemples, 📲 Applis carte) | construite avec le bloc Formules **Chute libre** : curseurs h et g, bouton Lâcher, barre qui descend, courbe h(t), t, hauteur, v ; temps réel par un TON |

### Coprocesseur ESP32 (firmware 4.1)

Carte ESP32 (programme `esp32/esp32_coproc`, image prête `esp32/esp32_coproc_v12.bin`) branchée par son câble USB sur
**CN13** (puces CH340, CP2102 ou CDC/CH9102). La carte choisit son mode par des lignes `~…`, l'ESP32 répond par des lignes `#…` :

| Commande | Effet |
|---|---|
| `~MODE OBDWIFI [nom]` | ELM327 WiFi : recherche du réseau OBD, TCP vers la passerelle:35000, pont transparent |
| `~MODE OBDBT [nom\|adresse] [code]` | ELM327 Bluetooth classique (recherche auto, code 1234) |
| `~MODE OBDBLE [nom]` | adaptateur BLE (services FFF0, FFE0, Nordic UART, OBDLink) |
| `~MODE NET nom\|motdepasse` | WiFi Internet : l'ESP32 donne l'heure (`#TIME`) |
| `~MODE OFF`, `~SCAN WIFI\|BT\|BLE`, `~STATUS`, `~SAVE`, `~NET nom\|mdp` | arrêt, recherches, état, mode gardé au démarrage, WiFi mémorisé |

**Analyse OBD autonome** (`~MODE ANALYSE`, mode par défaut) : l'ESP32 seul (sans la carte) rejoint l'ELM327 WiFi, lit protocole,
VIN, tension, codes défaut et 17 valeurs moteur, signale les anomalies (surchauffe, tension, mélange, ralenti) ; tout est sur
la page `http://192.168.4.1`, avec lecture / effacement des codes défaut.

**Téléphone** : l'ESP32 crée le WiFi `STM32-Studio` (mot de passe `stm32studio`) ; page `http://192.168.4.1` avec le journal
de la carte en direct, boutons d'applis, volume, modes de l'ESP32 et commande libre (`~AP OFF` pour couper ce WiFi).

Le bloc OBD choisit le mode tout seul (liaisons « ELM327 WiFi par l'ESP », « ELM327 Bluetooth par l'ESP32 »,
« OBD BLE par l'ESP32 ») ; l'appli **esp32** du menu permet de changer de mode et de chercher les appareils autour.
Compilation : cœur esp32 3.x, « ESP32 Dev Module », Partition Scheme « Huge APP ».

### Programmer l'ESP8266 depuis le studio

Bouton **📡 ESP8266** : choisir un `.bin` compilé pour l'ESP8266 (`esp8266/obd_esp8266_pont_v3.bin` est fourni,
ou IDE Arduino → *Croquis → Exporter les binaires compilés*), puis :
- **par la carte** : le fichier est copié dans `1:/esp/` et la carte programme l'ESP8266 branché sur **CN13**
  (DTR/RTS de la puce CH340/CP2102 pour le mode programmation, puis chargeur ROM, ≈ 1 min) ;
- **directement** : ESP8266 branché sur le PC, programmé en Web Serial (Chrome / Edge).
Dans l'explorateur, un `.bin` de la carte a aussi le menu « Programmer l'ESP8266 branché sur CN13 ».

## Tableau de bord voiture (OBD-II)

Exemple « Tableau de bord voiture » prévu pour la Renault Symbol / Thalia II (2008-2012) : vitesse, régime,
température d'eau, tension batterie, charge, air d'admission, carburant, compteur kilométrique et trajet.

| Module SN65HVD230 (3,3 V) | Carte | Prise OBD du véhicule |
|---|---|---|
| CTX | D14 (PB9, CAN1_TX) | |
| CRX | D15 (PB8, CAN1_RX) | |
| 3V3 / GND | 3V3 / GND | |
| CANH / CANL | | broche 6 / broche 14 |
| | GND | broches 4 et 5 |

**Avec un adaptateur ELM327 WiFi et un ESP8266** (choix par défaut du bloc *Mesure OBD-II*) : programme
`esp8266/obd_esp8266_pont` (Arduino). L'ESP8266 rejoint seul le WiFi de l'adaptateur et fait le pont série, 115200 bauds :
- **par câble USB** (firmware 3.4, `LIAISON_USB 1`, par défaut) : prise micro-USB de l'ESP8266 → câble OTG → **CN13**.
  Puces CH340/CH341 et CP2102/CP2104 reconnues toutes seules ; la carte alimente l'ESP8266 ; pas de clé USB en même temps ;
- **par fils** (`LIAISON_USB 0`) : ESP8266 D8 (TX) → carte D0, ESP8266 D7 (RX) ← carte D1, GND commun.

**Avec un adaptateur ELM327 WiFi par l'Ethernet** : l'adaptateur crée son réseau WiFi
(souvent « WiFi_OBDII », 192.168.0.10, port 35000). Brancher sur la prise Ethernet de la carte un mini-routeur WiFi
en mode client (WISP / bridge) connecté à ce réseau. L'ELM327 trouve seul le protocole (CAN ou ligne K) ; la console
affiche la version de l'adaptateur et le protocole du véhicule (`@I OBD protocole du vehicule : …`).

Alimentation de la carte : chargeur USB 12 V → 5 V de l'allume-cigare (ou convertisseur depuis la broche 16).
Le firmware cherche le calculateur en CAN 500 puis 250 kbit/s (requêtes 0x7DF, réponses 0x7E8…).
Le kilométrage total n'est pas une mesure OBD standard sur ce véhicule : le bloc *Compteur kilométrique* part de la
valeur saisie, ajoute la distance calculée avec la vitesse et la sauvegarde à chaque km (`0:/odometre.txt`).

## Matériel géré par le firmware 4.9

| Fonction | Détail |
|---|---|
| Écran / tactile | LCD 4,3" 480×272, FT5336 — texte, bouton, curseur, interrupteur, barre, LED, rectangle, cercle, ligne |
| Entrées | bouton USER (PI11), D0–D15 en TOR, A0–A5 analogiques (ADC3) |
| Sorties | LED LD1 (PI1), D0–D15 en TOR |
| Audio | 2 micros MEMS (niveau en dB + crête), prise casque CN10 à 48 kHz : 4 voix (blocs Son / Bip) + lecteur |
| MP3 | lecture sur la prise casque (minimp3) : 8 à 48 kHz, mono/stéréo, jusqu'à 320 kbit/s, depuis 0: ou 1: |
| Vidéo | plein écran au format `.svid` (images JPEG + son PCM) ; un MP4 se convertit dans l'explorateur du studio |
| Série | port COM du ST-Link, 115200 bauds |
| Flash QSPI 16 Mo | 14 Mo = disque interne **1:** (FAT, formaté au premier usage) ; Micron N25Q128A ou Winbond W25Q128J détectée automatiquement |
| Capacité d'un programme | 128 éléments d'écran, 400 blocs (mémoire LVGL : 2 Mo en SDRAM) |
| Lecteur MP3 (élément d'écran) | recherche automatique des .mp3 (microSD + 1:, 6 niveaux, 300 morceaux), liste, lecture / pause, précédent / suivant, position glissable, volume, enchaînement |
| OBD-II (CAN) | bloc *Mesure OBD-II* : PB8/PB9 + module SN65HVD230, prise OBD broches 6/14 |
| Clé USB | disque **2:** sur le port USB OTG FS (**CN13**, câble ou adaptateur OTG micro-USB), FAT16/FAT32 ; branchement à chaud, explorateur, lecteur MP3 |
| ESP8266 par USB | sur CN13 à la place de la clé : adaptateur USB-série CH340 / CP2102 vu comme port série 115200 bauds (pont OBD) |
| microSD | disque **0:** — FAT16/FAT32, noms longs — bloc Journal (`temps_ms;valeur`), explorateur dans le studio |
| Capture audio | micros vers le studio : 8 kHz mono µ-law, écoute + forme d'onde + WAV |
| Ethernet | DHCP, IP affichée en haut à droite de l'écran, serveur HTTP de fichiers (port 80) |
| Blocs « Formules » | mêmes calculs que l'appli `geo` (`geo_blk.c`, vérifiés contre la page HTML par `firmware/tools/geo_test/ref_blk.js` + `blk_test.c`) : cercle (aire, périmètre), arc et corde, Pythagore, Héron, Al-Kashi, loi des sinus, trigo, vérin (force en kg), courant moteur et calibre du disjoncteur, section du câble moteur (Cu PVC B2, 30 °C, chute ≤ 5 %), chute libre, portée d'un tir, loi binomiale, loi normale ; 3 entrées, 2 sorties ; calculés par le simulateur, l'interpréteur et l'export C |
| Formules | évaluateur scientifique (sin cos tan asin acos atan sinh cosh tanh sqrt exp ln log abs floor ceil round atan2 min max pow, ^ %, pi e, multiplication implicite) |
| Courbes | widget Graphique : tracé de y = f(x) avec échelle automatique, courbe défilante temps réel |
| Saisie | widget Saisie avec clavier scientifique tactile |
| Pas encore | bloc Envoi UDP (disponible seulement dans l'export C) |

## Onglets du studio

- **💾 Carte SD** : explorateur façon Windows (fil d'Ariane, arborescence, tri par colonne, double-clic,
  clic droit, glisser-déposer depuis le PC, F2 renommer, Suppr, Retour arrière). Aperçu des textes, images et WAV.
  **Par Ethernet** (câble RJ45 branché, IP détectée automatiquement par l'USB ou saisie en bas de l'explorateur) :
  transferts en HTTP, plusieurs centaines de Ko/s. **Par USB seul** : ≈ 7 à 10 Ko/s (port COM à 115200 bauds).
- **Médias** : clic droit sur un `.mp3` → « ▶ Écouter sur la carte », sur un `.svid` → « ▶ Lire sur l'écran de la carte ».
  Un `.mp4` (sur la carte ou sur le PC avec le bouton **🎬 Vidéo → carte**) est converti par le navigateur
  en `.svid` (480×272 max, 5 à 20 images/s, son 24 kHz) puis envoyé dans le dossier ouvert.
  Pendant une vidéo l'écran tactile est réservé au film : le toucher arrête la lecture.
- **🎤 Audio** : écoute des micros, oscilloscope, niveau, enregistrement en `.wav` sur le PC.

## Exemples intégrés (menu 📚 Exemples)

- **Calculatrice scientifique + courbes** : tape une formule (ex. `sin(x)*exp(-x/5)`), **=** affiche le résultat
  (x vaut la constante #5, modifiable en direct), **Tracer** dessine y = f(x) entre les constantes XMIN et XMAX.
- **Oscilloscope du micro** : niveau sonore en courbe défilante + barre.
- **Lecteur multimédia** : saisie du chemin, boutons Écouter MP3 / Voir vidéo / Stop, volume, temps écoulé.
- **Démo marche / arrêt**.

## Protocole série (PC → carte)

```
@P BEGIN / lignes C|W|B / @P END <somme>   téléversement
@S <id> <valeur>   constante en direct     @R / @X   marche / arrêt
@?                 infos                   @E        efface le programme
@AC 1 <gain> / @AC 0   capture audio (trames binaires 'A')
@FS  @FL <dossier>  @FR <fichier>  @FO <fichier>  @FW <base64>  @FC  @FX
@FD <chemin>  @FM <dossier>  @FN <ancien>|<nouveau>       microSD
```
@IP a.b.c.d [masque] [passerelle]   adresse fixe au lieu du DHCP
@MP3 <fichier>  @VID <fichier.svid>  @STOP          lecture multimédia (MP3 et WAV)
@LOAD <fichier.stp>                 change de programme
@T <secondes depuis 1970>           met la carte à l'heure (envoyé par le studio à la connexion)
@ESPFLASH <fichier.bin>             programme l'ESP8266 branché sur CN13 (chargeur ROM, comme esptool)
@ESP <commande>                     commande directe au coprocesseur ESP32 (ex. @ESP SCAN BT)
@USB                                état de la liaison USB-série (ESP8266) : octets reçus/envoyés, premiers octets
```

## API HTTP (Ethernet)

```
GET    /api/info   /api/df   /api/ls?p=/dossier
GET    /f/<chemin>          télécharger        PUT /f/<chemin>   envoyer (écrase)
DELETE /f/<chemin>          supprimer          POST /api/mkdir?p=…   POST /api/mv?a=…&b=…
```
Exemple : `curl -T photo.bmp http://192.168.1.42/f/Images/photo.bmp`

Studio servi par la carte : `GET /` (page compressée), `POST /api/rx` (commandes, même protocole que l'USB),
`GET /api/log?s=pos` (sortie texte), `GET /api/audio?s=pos` (capture µ-law).
La page est intégrée à la compilation par `firmware/tools/html2c.py` (dernière version de `studio/`).

```
Trames binaires carte → PC : `0x01, type ('A' audio, 'F' fichier), longueur 16 bits LE, données`.
La carte répond `@OK`, `@ERR`, `@W`, `@I` et envoie `@D id.sortie=valeur …` toutes les 100 ms.

## Compiler en local

```
cd firmware
./deps.sh        # sources ST (versions de STM32CubeF7) + LVGL v9.2.2
make -j8         # build/stm32studio-fw.bin
```
Prérequis : `gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`, `git`, `make`.

Mémoire : flash 0x08000000–0x080BFFFF pour le firmware, secteur 7 (0x080C0000) pour le programme du studio.

## Coprocesseur STM32F4DISCOVERY (branche f4disco)

Une STM32F4DISCOVERY branchée par sa prise micro-USB **CN5** sur **CN13** devient un coprocesseur (à la place de l'ESP32 :
une seule carte à la fois sur CN13 ; la pile USB hôte de la F746 n'a pas de classe hub). Firmware `f4disco_fw_v4.bin`,
protocole, broches libres et conseils d'alimentation dans [`f4disco/PROTOCOLE.md`](f4disco/PROTOCOLE.md).

* Entrées/sorties : sorties et entrées TOR, ADC 12 bits, PWM, servos sur les broches libres de la F4.
* Capteurs : accéléromètre (LIS3DSH ou LIS302DL, détecté), niveau du micro MP45DT02, bouton bleu, 4 LED.
* Calcul : formules du studio (`expr.c`) et formules de géométrie/physique (`geo_blk.c`), mêmes fichiers que la F746.
* Audio : bips sur le casque de la F4 (CS43L22), lecture d'un WAV de la F746 (`@F4PCM 0:/son.wav`, 16 bits, 8 à 48 kHz)
  et son du lecteur MP3/radio/vidéo de la F746 sur le casque de la F4 (`@F4AUDIO 1`, bloc **Son du lecteur → F4**,
  bouton « MP3 > F4 » de l'appli exemple ; stéréo 48 kHz avec `f4disco_fw_v4.bin`, environ 1/4 s de retard).
* Studio : catégorie **F4DISCOVERY** (LED, bouton, sortie/entrée TOR, ADC, PWM, servo, accéléromètre, micro, bip, formule)
  et appli exemple **Coprocesseur F4DISCOVERY** (menu Exemples et menu des applis).
* Console : `@F4 <ligne>` (commande brute), `@F4PCM fichier`, `@F4AUDIO 1|0`, état dans `@USB`. F4 absente : blocs à 0, `@W F4 absente`.
* Alimenter la F4 par sa prise ST-Link **CN1** (son CN5 ne l'alimente pas).
* **32F429IDISCOVERY avec écran** à la place de la F4DISCOVERY (`f429disco_fw_v3.bin`, prise **CN6** sur CN13, F746 n° 78,
  studio v37) : écran 2,4 pouces piloté par la F746 et gyroscope L3GD20 (catégorie **F4 écran (F429)** : texte, barre,
  bouton tactile, toucher, gyroscope)
  et appli exemple **Écran de la F429**. Pas d'accéléromètre, de micro ni de son sur cette carte : voir f4disco/PROTOCOLE.md.
