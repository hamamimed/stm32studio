# STM32 Studio — 32F746GDISCOVERY

Studio de programmation par blocs (logique + écran tactile + audio) pour la carte
**STM32F746G-DISCO**, et son firmware interpréteur.

```
studio/stm32studio-pc_v7.html   éditeur (Chrome ou Edge sur PC)
firmware/                       firmware C HAL + LVGL v9 (compilé par GitHub Actions)
```

## 1. Flasher le firmware (une seule fois)

1. Onglet **Actions** → dernier build vert → télécharger `stm32studio-fw` (ou la page **Releases** si un tag `v*` existe).
2. Brancher la carte par l'USB du ST-Link (**CN14**). Un lecteur `DIS_F746NG` apparaît.
3. Copier `stm32studio-fw.bin` sur ce lecteur. La carte se reprogramme et redémarre.
   L'écran affiche « En attente d'un programme ».

(Autre possibilité : STM32CubeProgrammer, fichier `.hex`.)

## 2. Utiliser le studio

**Par Ethernet (recommandé)** : la page du studio est intégrée au firmware. Branche le câble RJ45,
lis l'adresse IP en haut à droite de l'écran, puis ouvre `http://<IP de la carte>/` dans Chrome ou Edge.
Tout passe alors par le réseau : téléversement, debug live, console, constantes, explorateur microSD,
capture audio — sans câble USB. (Web Serial n'est pas disponible sur une page http : c'est normal.)

**Par USB** :

1. Ouvrir `studio/stm32studio-pc_v7.html` dans Chrome ou Edge.
2. Dessiner le schéma (onglet Logique) et l'écran (onglet Écran 480×272). ▶ Simuler pour tester sur le PC.
3. 🔌 **Connecter USB** → choisir « STLink Virtual COM Port ».
4. ⬆ **Téléverser** : le programme est envoyé, enregistré en flash et lancé tout de suite.
   Il redémarre tout seul à la mise sous tension.
5. **Debug live** affiche les valeurs de la carte sur les fils ; une Constante se modifie en direct.

## Matériel géré par le firmware 1.5

| Fonction | Détail |
|---|---|
| Écran / tactile | LCD 4,3" 480×272, FT5336 — texte, bouton, curseur, interrupteur, barre, LED, rectangle, cercle, ligne |
| Entrées | bouton USER (PI11), D0–D15 en TOR, A0–A5 analogiques (ADC3) |
| Sorties | LED LD1 (PI1), D0–D15 en TOR |
| Audio | 2 micros MEMS (niveau en dB + crête), prise casque CN10 : 4 voix (blocs Son / Bip) |
| Série | port COM du ST-Link, 115200 bauds |
| microSD | FAT16/FAT32, noms longs — bloc Journal (`temps_ms;valeur`), explorateur dans le studio |
| Capture audio | micros vers le studio : 8 kHz mono µ-law, écoute + forme d'onde + WAV |
| Ethernet | DHCP, IP affichée en haut à droite de l'écran, serveur HTTP de fichiers (port 80) |
| Formules | évaluateur scientifique (sin cos tan asin acos atan sinh cosh tanh sqrt exp ln log abs floor ceil round atan2 min max pow, ^ %, pi e, multiplication implicite) |
| Courbes | widget Graphique : tracé de y = f(x) avec échelle automatique, courbe défilante temps réel |
| Saisie | widget Saisie avec clavier scientifique tactile |
| Pas encore | bloc Envoi UDP (disponible seulement dans l'export C) |

## Onglets du studio

- **💾 Carte SD** : explorateur façon Windows (fil d'Ariane, arborescence, tri par colonne, double-clic,
  clic droit, glisser-déposer depuis le PC, F2 renommer, Suppr, Retour arrière). Aperçu des textes, images et WAV.
  **Par Ethernet** (câble RJ45 branché, IP détectée automatiquement par l'USB ou saisie en bas de l'explorateur) :
  transferts en HTTP, plusieurs centaines de Ko/s. **Par USB seul** : ≈ 7 à 10 Ko/s (port COM à 115200 bauds).
- **🎤 Audio** : écoute des micros, oscilloscope, niveau, enregistrement en `.wav` sur le PC.

## Exemples intégrés (menu 📚 Exemples)

- **Calculatrice scientifique + courbes** : tape une formule (ex. `sin(x)*exp(-x/5)`), **=** affiche le résultat
  (x vaut la constante #5, modifiable en direct), **Tracer** dessine y = f(x) entre les constantes XMIN et XMAX.
- **Oscilloscope du micro** : niveau sonore en courbe défilante + barre.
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
