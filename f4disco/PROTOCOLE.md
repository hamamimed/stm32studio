# Protocole F746 ↔ F4DISCO (version 3, firmware F4 n° 4 ; version 4 sur la 32F429IDISCOVERY, firmware F429 n° 3)

La STM32F4DISCOVERY (STM32F407VG, carte MB997) est un appareil USB CDC (port COM virtuel ST, **0483:5740**)
branché par sa prise micro-USB **CN5** sur la prise **CN13** de la 32F746GDISCOVERY.

* Lignes de texte ASCII terminées par `\n` (`\r\n` accepté), 200 caractères au plus.
* **F746 → F4** : une commande par ligne, qui commence par `!`. Le nom de la commande peut être en minuscules.
  Les lignes qui ne commencent pas par `!` sont ignorées.
* **F4 → F746** : chaque commande reçoit **une** ligne de réponse qui commence par `$`, ou `$ERR message`.
  La F4 envoie aussi des lignes d'événement sans qu'on les demande (`$BTN`, `$DIN`, `$ADC`, `$ACC`, `$MIC`).
* Le débit annoncé (115200 bauds) n'a pas d'effet : c'est de l'USB plein débit (12 Mbit/s). La F746 n'envoie pas
  SET_LINE_CODING à la F4 (inutile ; la pile USB de la F4 restait bloquée sur cette requête).
* Contrôle de flux : la F4 ne lit plus de commande tant que son tampon d'émission (2 Ko) a moins de 256 octets libres ;
  l'USB retient alors l'émetteur (NAK). Aucun octet n'est perdu (200 `!PING` d'affilée → 200 `$PONG` en 15 ms).
* Nombres : séparateur décimal = point ; réels affichés avec 7 chiffres significatifs.
* Broches : `Pxn`, par exemple `PD0`, `PE15` (majuscules ou minuscules), ports A à E.

## Commandes

| Commande | Réponse | Rôle |
|---|---|---|
| `!HELLO` | `$HELLO F4DISCO v3 fw=4 acc=LIS302DL audio=CS43L22` | version du protocole (`v3`), du firmware (`fw=4`), accéléromètre détecté par WHO_AM_I (`LIS3DSH`, `LIS302DL` ou `aucun`), codec audio (`CS43L22` ou `aucun`) |
| `!PING` | `$PONG ms` | temps depuis le démarrage de la F4, en ms |
| `!LED n v` | `$LED n v` | LED `n` : `0` verte PD12, `1` orange PD13, `2` rouge PD14, `3` bleue PD15 (ou `V`/`G`, `O`, `R`, `B`) ; `v` = `0`, `1` ou `T` (inverser) |
| `!LEDS [m]` | `$LEDS m` | les 4 LED d'un coup (masque 0 à 15, bit n = LED n) ; sans argument : lecture |
| `!BTN` | `$BTN v` | bouton bleu PA0 (1 = appuyé) |
| `!DOUT Pxn v` | `$DOUT Pxn v` | sortie push-pull ; `v` = `0`, `1` ou `T` |
| `!DIN Pxn [UP\|DOWN\|NONE]` | `$DIN Pxn v` | entrée, avec résistance de rappel ; la broche est ensuite surveillée : `$DIN Pxn v` à chaque changement (anti-rebond 10 ms, 16 broches au plus) |
| `!ADC Pxn [ms]` | `$ADC Pxn brut` | mesure 12 bits (0..4095 pour 0..3 V, moyenne de 4) ; avec `ms` (≥ 10) : envoi périodique ; `ms` = 0 : arrêt |
| `!PWM Pxn f %` | `$PWM Pxn f_réelle %` | PWM à `f` Hz (1 Hz à 1 MHz), rapport cyclique 0..100 % ; `f` = 0 : arrêt (sortie à 0) |
| `!SERVO Pxn angle` | `$SERVO Pxn angle` | servo de modélisme : 50 Hz, impulsion de 0,5 ms (0°) à 2,5 ms (180°) ; `OFF` : arrêt |
| `!ACC [ms]` | `$ACC x y z` | accélération en mg (LIS3DSH : 0,06 mg/bit ; LIS302DL : 18 mg/bit) ; avec `ms` (≥ 10) : envoi périodique ; `0` : arrêt |
| `!MIC ms` | `$OK MIC ms` puis `$MIC dB` | niveau du micro MP45DT02 (dB approximatifs : environ 70 dans une pièce calme), envoyé toutes les `ms` (≥ 20) ; `0` : `$MIC OFF` |
| `!MICRAW` | `$MICRAW uns=n/16384 …` | diagnostic : proportion de 1 dans le flux PDM (≈ 50 % au repos) et premiers mots |
| `!CALC id [x=… a=… b=…] formule` | `$CALC id valeur` | formule de STM32 Studio (même fichier `expr.c` que la F746 : `+ - * / ^`, `sin cos tan asin acos atan sinh cosh tanh sqrt exp ln log abs floor ceil round min max pow`, `pi`, `e`) ; `nan` si le calcul échoue ; `$ERR CALC id formule invalide (position p)` |
| `!GEO id n a [b] [c]` | `$GEO id y1 y2` | formule n° `n` de `geo_blk.c` (même fichier que la F746), voir plus bas |
| `!TONE f ms vol` | `$TONE f ms vol` | bip sinusoïdal sur la prise casque de la F4 (CN4) : 20 à 20000 Hz, durée en ms, volume 0..100 |
| `!VOL v` | `$VOL v` | volume général du CS43L22 (0..100, 75 au démarrage) |
| `!PCM débit [2]` | `$PCM débit place voies` | début d'un flux PCM 16 bits mono, ou stéréo entrelacé G D avec `2` (protocole v3), 8000 à 48000 Hz (rééchantillonné à 48 kHz ; à 48 kHz recopié tel quel) ; `place` = octets libres |
| `!PCMD n` + `n` octets | `$PCMD place` | bloc de `n` octets binaires (1 à 4096, petit-boutiste, trames entières : multiple de 2 en mono, de 4 en stéréo) ; réponse après le dernier octet |
| `!PCMD 0` | `$PCMD place` | place libre seulement (sans données) |
| `!PCM 0` (ou `!PCM`) | `$PCM 0 sous-alim n` | fin du flux ; `n` = nombre de fois où la réserve s'est vidée |
| `!STOP` | `$OK STOP` | arrête tous les envois périodiques (ADC, ACC, MIC, surveillance DIN), le son et le flux PCM |

Événements : `$BTN v` (anti-rebond 20 ms), `$DIN Pxn v`, `$ADC Pxn brut`, `$ACC x y z`, `$MIC dB`.

Erreurs : `$ERR commande inconnue X`, `$ERR broche inconnue X`, `$ERR broche occupee Pxn`, `$ERR Pxn sans ADC (…)`,
`$ERR Pxn sans PWM (…)`, `$ERR Pxn : TIM3 deja a 2000 Hz pour PB4 (une frequence par timer)`, `$ERR LED : numero 0 a 3`, …

### Flux PCM (crédit)

1. `!PCM 48000 2` → `$PCM 48000 65534 2` : la réserve de la F4 (32768 échantillons en mémoire CCM : 0,34 s en stéréo
   48 kHz, 2 s en mono 16 kHz) est vide.
2. L'émetteur envoie des blocs `!PCMD n\n` suivis de `n` octets, sans dépasser la place annoncée moins ce qu'il a déjà
   envoyé et dont il attend encore la réponse. Chaque bloc reçoit `$PCMD place`.
3. La lecture commence quand la réserve est pleine au quart. Quand la place est trop petite, l'émetteur attend un peu
   puis redemande avec `!PCMD 0` (sans cela personne ne relancerait l'échange).
4. `!PCM 0` à la fin. Une sous-alimentation à la fin du fichier est normale (la réserve se vide avant l'arrêt).

### Formules `!GEO` (`geo_blk.c`, comme les blocs « Formules » du studio)

| n | entrées | sorties |
|---|---|---|
| 0 | r | aire, périmètre du cercle |
| 1 | r, angle (°) | arc, corde |
| 2 | a, b | hypoténuse, aire du triangle rectangle |
| 3 | a, b, c | aire (Héron, `nan` si impossible), périmètre |
| 4 | b, c, angle A (°) | côté a (Al-Kashi), aire |
| 5 | a, A (°), B (°) | côtés b et c (loi des sinus) |
| 6 | angle (°), hypoténuse | côté opposé, côté adjacent |
| 7 | P (bar), D (mm), rendement (%) | force du vérin (kg), (N) |
| 8 | P (kW), U (V), phases | courant (A), calibre du disjoncteur (A) |
| 9 | P (kW), longueur (m), phases | section (mm²), chute de tension (%) |
| 10 | h (m), g (m/s²) | durée de la chute (s), vitesse à l'arrivée (m/s) |
| 11 | v0 (m/s), angle (°), h0 (m) | portée (m), durée du vol (s) |
| 12 | n, p, k | P(X = k), P(X ≤ k) (loi binomiale) |
| 13 | moyenne, écart-type, x | P(X ≤ x), z (loi normale) |

## Broches

Refusées (occupées sur la MB997) : PA0 (bouton), PA4 PC7 PC10 PC12 PB6 PB9 PD4 (CS43L22), PA5 PA6 PA7 PE3 PE0 PE1
(accéléromètre), PB10 PC3 (micro), PA9 PA10 PA11 PA12 PC0 PD5 (USB OTG, CN5), PA13 PA14 PB3 (SWD),
PD12 à PD15 (LED), PB2 (BOOT1), PH0 PH1 PC14 PC15 (quartz).

Libres : PA1 PA2 PA3 PA8 PA15, PB0 PB1 PB4 PB5 PB7 PB8 PB11 à PB15, PC1 PC2 PC4 PC5 PC6 PC8 PC9 PC11 PC13,
PD0 à PD3, PD6 à PD11, PE2, PE4 à PE15.

* ADC (ADC1) : PA1 PA2 PA3 PB0 PB1 PC1 PC2 PC4 PC5 — 3 V au plus.
* PWM et servos, **une fréquence par timer** (les broches d'un même timer la partagent ; une 2e fréquence est refusée) :
  TIM2 : PA1 PA2 PA3 PA15 · TIM3 : PB0 PB1 PB4 PB5 · TIM4 : PB7 PB8 · TIM12 : PB14 PB15 · TIM8 : PC6 PC8 PC9 ·
  TIM9 : PE5 PE6 · TIM1 : PE9 PE11 PE13 PE14. Un servo (50 Hz) et une PWM à 1 kHz vont donc sur deux timers
  différents (par exemple servo PE9, PWM PB4).
* Les broches sont en 3,3 V. Ne pas leur appliquer 5 V sans vérifier dans la notice du STM32F407 qu'elles le tolèrent
  (et jamais sur une entrée analogique).

## Alimentation

* Sur le bureau : la F4 par sa prise ST-Link **CN1** (PC ou chargeur USB), la F746 par la sienne. Le câble CN5 ↔ CN13
  sert aux données ; d'après le manuel UM1472, le 5 V de CN5 (VBUS) va seulement à PA9 (détection, LED LD7) et
  n'alimente pas la carte (schéma de CN5 non vérifié sur la carte elle-même).
* En voiture : un chargeur USB double 5 V / 2 A sur l'allume-cigare, une sortie par carte (CN1 de la F4, prise ST-Link
  de la F746). La F4 peut aussi recevoir un 5 V régulé sur sa broche **5V** quand CN1 n'est pas branché (UM1472 § 7.4).
* Ne pas tirer plus de 100 mA des broches 5V/3V de la F4. Servos : alimentation séparée, masses reliées.

## Côté F746 (firmware 4.10, n° 74)

* `@USB` : état de CN13 et lignes `@I F4 : presente (…), bouton, LED, lignes recues, erreurs` et
  `@I F4 : blocs n, acc x y z mg (période), micro dB (période)` (+ `@I F4 PCM : …` pendant un flux).
* `@F4 <ligne>` : envoie une ligne brute (ex. `@F4 !LED 1 1`) ; les réponses s'affichent pendant 1,5 s (`@I F4 : $…`).
* `@F4PCM fichier.wav` : joue un WAV PCM 16 bits (mono ou stéréo, 8 à 48 kHz ; stéréo mélangé en mono avec une F4 en protocole v2) de la carte microSD
  (`0:`) ou de la flash (`1:`) sur le casque de la F4 ; `@F4PCM` seul : arrêt.
* `@F4AUDIO 1` / `@F4AUDIO 0` : le son du lecteur (MP3, radio, son des vidéos et WAV du lecteur) sort sur le casque de
  la F4 / de la F746. Avec une F4 en protocole v3 : stéréo 48 kHz tel que la F746 le joue (192 Ko/s) ; avec une F4 en
  v2 : mono 24 kHz. Volume du lecteur appliqué ; la F4 garde environ 1/4 s d'avance, donc le son arrive avec ce retard
  (gênant seulement pour les vidéos). Le réglage reste d'une
  appli à l'autre (pas après un redémarrage). Si la F4 est absente ou débranchée, le son revient tout seul sur la F746 ;
  un `@F4PCM` passe avant. Les bips et sons des blocs de la F746 restent sur la F746.
  Si le flux est coupé côté F4 (`!STOP`, `!PCM 0`), la F746 le rouvre.
* Blocs (catégorie F4DISCOVERY du studio) : `F4_LED`, `F4_BTN`, `F4_DOUT`, `F4_DIN`, `F4_ADC`, `F4_PWM`, `F4_SERVO`,
  `F4_ACCEL` (sorties x y z), `F4_MIC`, `F4_TONE` (front montant de GO ; Hz en entrée, ou le réglage si l'entrée vaut 0),
  `F4_CALC` (sorties y et OK ; recalcul quand x, a ou b changent), `F4_AUDIO` (front montant : son du lecteur F746 ↔ F4 ;
  sortie 1 = vers la F4).
  Au chargement d'un programme, la F746 envoie `!STOP` puis les abonnements (`!DIN`, `!ADC`, `!ACC`, `!MIC`) ; ensuite
  elle n'envoie `!LED`, `!DOUT`, `!PWM`, `!SERVO` que si la valeur change (50 envois par seconde au plus par bloc).
  Si la F4 est rebranchée, tout est renvoyé.
* F4 absente : les blocs donnent 0 et la console reçoit `@W F4 absente …` (au plus toutes les 30 s), sans plantage.

## Version 4 : 32F429IDISCOVERY avec écran et gyroscope (firmware `f429disco_fw_v3.bin`, F746 n° 78)

Même liaison (prise micro-USB **CN6** de la F429 sur **CN13**), mêmes commandes que la version 3, plus l'écran.
`$HELLO F4DISCO v4 fw=3 carte=F429 acc=aucun audio=aucun ecran=240x320,tactile gyro=L3GD20`

* Absents sur la F429 : accéléromètre, micro, son (`$ERR … absent sur la F429`). LED : `0` verte PG13, `2` rouge PG14.
* Broches libres : PA5 PB4 PB7 PC3 PC8 PC11 PC12 PC13 PD2 PD4 PD5 PD7 PE2..PE6 PF6 PG2 PG3 PG9 (ports A à G) ;
  ADC : PA5 PC3 ; PWM : PA5 PB4 PB7 PC8 PE5 PE6.

### Écran `!LCD` (ILI9341 240 × 320, image en RAM interne envoyée par le LTDC)

Les commandes de dessin **ne répondent rien** (sauf `$ERR`) : la F746 peut en envoyer beaucoup.
Couleurs : `rrggbb`, `#rrggbb` ou `noir blanc rouge vert bleu jaune orange gris cyan violet` ; `-` = fond transparent.

| Commande | Effet |
|---|---|
| `!LCD` | `$LCD 240x320,tactile largeur hauteur` |
| `!LCD ROT r` | orientation 0 portrait (CN6 en bas), 1 paysage, 2, 3 retournés → `$LCD ROT r l h` |
| `!LCD CLR [couleur]` | efface tout l'écran |
| `!LCD TXT x y taille couleur fond texte…` | texte UTF-8 jusqu'à la fin de la ligne ; taille 1 à 5 (5×8, 7×12, 11×16, 14×20, 17×24 pixels) ; accents retirés |
| `!LCD RECT x y l h couleur` | rectangle plein |
| `!LCD CADRE x y l h couleur` | contour |
| `!LCD LINE x0 y0 x1 y1 couleur` | segment |
| `!LCD BAR x y l h pourcent couleur [fond]` | jauge horizontale (verticale si h > l) |

### Toucher (STMPE811)

Événements sans demande : `$TOUCH x y` quand le doigt se pose ou bouge de plus de 2 pixels (toutes les 20 ms au plus),
`$TOUCH -1 -1` quand il se lève. Coordonnées dans l'orientation choisie par `!LCD ROT`.

### Gyroscope `!GYRO` (L3GD20, ou I3G4250D sur les cartes récentes ; SPI5 partagé avec l'écran, sélection PC1)

Gamme ±500 °/s, 95 mesures par seconde. Le zéro est pris au démarrage de la F429 puis suit lentement la dérive du capteur
quand la carte est immobile (moins de 1,5 °/s sur les 3 axes).

| Commande | Réponse |
|---|---|
| `!GYRO` | `$GYRO x y z` en °/s (une décimale), ou `$ERR GYRO : pas de gyroscope (WHO_AM_I = …)` |
| `!GYRO ms` | une ligne `$GYRO` toutes les ms (10 au moins) ; `!GYRO 0` arrête ; `!STOP` aussi |
| `!GYRO Z` | nouveau zéro (32 mesures, environ 0,4 s, carte immobile), puis `$GYRO` |

### Côté F746 (n° 78) et studio (v37)

* Blocs de la catégorie **F4 écran (F429)** : **Écran de la F429** (orientation, fond ; front montant sur EFF = effacer et
  redessiner), **Texte** (`{}` remplacé par la valeur de IN), **Barre** (min, max), **Bouton tactile** (sortie 1 tant que
  le doigt est dedans), **Toucher** (doigt, x, y), **Gyroscope** (x, y, z en °/s, ou angles en ° calculés par la F746 ;
  front montant sur ZÉRO : nouveau zéro et angles remis à 0 ; la F746 demande aussi un zéro à chaque chargement de
  programme). 24 blocs d'écran au plus.
* La F746 efface l'écran de la F4 et redessine tout au chargement d'un programme et quand la F4 se rebranche ;
  ensuite seulement ce qui change, 10 fois par seconde au plus par bloc.
* Appli exemple **Écran de la F429** (menu Exemples, bouton « F429 » du menu des applis) : angle autour de z affiché
  sur les deux écrans ; « Redessiner F429 » remet aussi l'angle à 0.
