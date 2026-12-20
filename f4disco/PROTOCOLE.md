# Protocole F746 ↔ F4DISCO (version 1)

La STM32F4DISCOVERY (STM32F407VG, carte MB997) est un appareil USB CDC (port COM virtuel ST, **0483:5740**)
branché par sa prise micro-USB **CN5** sur la prise **CN13** de la 32F746GDISCOVERY.

* Lignes de texte ASCII terminées par `\n` (`\r\n` accepté), 200 caractères au plus.
* **F746 → F4** : une commande par ligne, qui commence par `!`. Le nom de la commande peut être en minuscules.
  Les lignes qui ne commencent pas par `!` sont ignorées.
* **F4 → F746** : chaque commande reçoit **une** ligne de réponse qui commence par `$`, ou `$ERR message`.
  La F4 envoie aussi des lignes d'événement sans qu'on les demande (ex. `$BTN 1`).
* Le débit annoncé (115200 bauds) n'a pas d'effet : c'est de l'USB plein débit (12 Mbit/s).

## Commandes de la version 1 (étape 1)

| Commande | Réponse | Rôle |
|---|---|---|
| `!HELLO` | `$HELLO F4DISCO v1 fw=1 acc=LIS3DSH` | présentation : version du protocole (`v1`), du firmware (`fw=1`), accéléromètre détecté par WHO_AM_I (`LIS3DSH`, `LIS302DL` ou `aucun`) |
| `!PING` | `$PONG ms` | temps depuis le démarrage de la F4, en ms |
| `!LED n v` | `$LED n v` | LED `n` : `0` verte PD12, `1` orange PD13, `2` rouge PD14, `3` bleue PD15 (ou `V`/`G`, `O`, `R`, `B`) ; `v` = `0`, `1` ou `T` (inverser) |
| `!LEDS [m]` | `$LEDS m` | les 4 LED d'un coup (masque 0 à 15, bit n = LED n) ; sans argument : lecture |
| `!BTN` | `$BTN v` | bouton bleu PA0 (1 = appuyé) |
| `!STOP` | `$OK STOP` | arrête les envois périodiques et les sons (étapes suivantes) |

Événement : `$BTN v` à chaque appui et relâchement du bouton bleu (anti-rebond 20 ms).

Erreurs : `$ERR commande inconnue X`, `$ERR LED : numero 0 a 3`, … (plus tard : `$ERR broche occupee`).

## Prévu pour les étapes suivantes

`!DOUT PD0 1`, `!DIN PE5 UP` → `$DIN PE5 0`, `!ADC PC1` → `$ADC PC1 2048`, `!PWM PB4 1000 50`, `!SERVO PB0 90`,
`!ACC 50` → `$ACC x y z` (mg, toutes les 50 ms), `!MIC 100` → `$MIC niveau`, `!CALC id expression` → `$CALC id valeur`,
`!TONE f ms volume`, `!PCM 16000` + blocs binaires.

## Broches

Refusées (occupées sur la MB997) : PA0 (bouton), PA4 PC7 PC10 PC12 PB6 PB9 PD4 (CS43L22), PA5 PA6 PA7 PE3 PE0 PE1
(accéléromètre), PB10 PC3 (micro), PA9 PA10 PA11 PA12 PC0 PD5 (USB OTG, CN5), PA13 PA14 PB3 (SWD),
PD12 à PD15 (LED), PB2 (BOOT1), PH0 PH1 PC14 PC15 (quartz).
Libres : PA1 PA2 PA3 PA8 PA15, PB0 PB1 PB4 PB5 PB7 PB8 PB11 à PB15, PC1 PC2 PC4 PC5 PC6 PC8 PC9 PC11 PC13,
PD0 à PD3, PD6 à PD11, PE2, PE4 à PE15.

## Côté F746 (firmware 4.10)

* `@USB` : état de CN13 et ligne `@I F4 : presente (F4DISCO v1 fw=1 acc=…), bouton 0, LED 0000, …`.
* `@F4 <ligne>` : envoie une ligne brute (ex. `@F4 !LED 1 1`) ; les réponses s'affichent pendant 1,5 s (`@I F4 : $…`).
* Blocs : `F4_LED` (n0 = n° de LED, entrée IN), `F4_BTN` (sortie Q). La F746 n'envoie `!LED` que si la valeur change.
* F4 absente : les blocs donnent 0 et la console reçoit `@W F4 absente …` (au plus toutes les 30 s).
