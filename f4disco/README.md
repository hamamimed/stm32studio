# f4disco — coprocesseur STM32F4DISCOVERY pour STM32 Studio

* `./deps.sh` puis `make` → `build/f4disco-fw.bin` (livré sous le nom `f4disco_fw_vN.bin`).
* Flasher par le ST-Link de la carte (prise CN1), par exemple :
  `STM32_Programmer_CLI -c port=SWD -w f4disco_fw_v3.bin 0x08000000 -v -rst`
* Essai depuis le PC : brancher CN5 sur le PC, puis `python tools/test_f4.py [--btn] [--son]`.
* Protocole : [PROTOCOLE.md](PROTOCOLE.md).
