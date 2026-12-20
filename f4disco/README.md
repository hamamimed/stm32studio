# f4disco — coprocesseur STM32F4DISCOVERY pour STM32 Studio

* `./deps.sh` puis `make` → `build/f4disco-fw.bin` (livré sous le nom `f4disco_fw_vN.bin`).
* Flasher par le ST-Link de la carte (prise CN1), par exemple :
  `STM32_Programmer_CLI -c port=SWD -w f4disco_fw_v4.bin 0x08000000 -v -rst`
* Essai depuis le PC : brancher CN5 sur le PC, puis `python tools/test_f4.py [--btn] [--son]`.
* Protocole : [PROTOCOLE.md](PROTOCOLE.md).

## Variante 32F429IDISCOVERY (écran 2,4 pouces) — f429disco_fw_v1

Même coprocesseur, mêmes commandes, compilé depuis les mêmes sources :

    make BOARD=F429      ->  build429/f429disco-fw.bin   (livré : f429disco_fw_v1.bin)

- Branchement : prise micro-USB **CN6** (USB OTG HS, PHY plein débit intégré, PB14/PB15) sur **CN13** de la F746 ;
  mini-USB **CN1** (ST-Link) sur le PC. PC4 reste à 1 : le 5 V de CN6 n'est pas fourni par la F429.
- `$HELLO F4DISCO v3 fw=1 carte=F429 acc=aucun audio=aucun`
- LED : `0` verte PG13, `2` rouge PG14 (1 et 3 : `$ERR LED n absente sur cette carte`). Bouton bleu PA0.
- Pas d'accéléromètre, de micro ni de sortie son : `!ACC`, `!MIC`, `!TONE`, `!PCM`… répondent `$ERR … absent sur la F429`.
  La F746 (fw v76) garde alors le son du lecteur sur sa prise casque.
- Étape 1 : aucune broche n'est encore proposée à `!DOUT`/`!DIN`/`!ADC`/`!PWM`/`!SERVO` ; l'écran viendra ensuite.
- Programmation : le ST-Link de certaines cartes a un firmware ancien (V2J27) refusé par STM32CubeProgrammer ;
  `ST-LINK_CLI.exe -c SWD UR -P f429disco_fw_v1.bin 0x08000000 -V -Rst` (STM32 ST-LINK Utility) fonctionne.
  Si la carte reste dans le chargeur de ST (PC = 0x1FFF…), vérifier l'option BFB2 : `ST-LINK_CLI.exe -c SWD UR -OB BFB2=0`.
