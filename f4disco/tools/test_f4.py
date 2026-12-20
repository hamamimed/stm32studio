#!/usr/bin/env python3
"""test_f4.py — essai du firmware f4disco depuis le PC (pyserial).
Brancher la prise micro-USB CN5 de la STM32F4DISCOVERY sur le PC (la carte alimentée par CN1), puis :
    python test_f4.py            (cherche le port 0483:5740 tout seul)
    python test_f4.py COM12      (port donné)
    python test_f4.py --btn      (attend aussi un appui sur le bouton bleu)
    python test_f4.py --son      (joue aussi une gamme de 4 s en PCM 16 kHz sur le casque de la F4)
Version 2 du script (protocole v2, firmware F4 n° 3).
"""
import sys, time, math, struct
import serial
from serial.tools import list_ports

def find_port():
    for p in list_ports.comports():
        if p.vid == 0x0483 and p.pid == 0x5740:
            return p.device
    return None

def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    port = args[0] if args else find_port()
    if not port:
        print("F4DISCO introuvable : aucun port 0483:5740 (CN5 branché sur le PC ?)"); return 2
    s = serial.Serial(port, 115200, timeout=0.005)
    s.reset_input_buffer()
    ok = fail = 0

    def ask(cmd, expect=None, wait=0.5):
        nonlocal ok, fail
        s.write((cmd + "\n").encode())
        t0 = time.time(); lines = []; buf = b""
        while time.time() - t0 < wait:
            buf += s.read(256)
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1); l = l.decode(errors="replace").strip()
                if l: lines.append(l)
            if expect and any(l.startswith(expect) for l in lines): break
        dt = (time.time() - t0) * 1000
        good = expect is None or any(l.startswith(expect) for l in lines)
        ok += good; fail += not good
        print("%-26s -> %-46s %s (%.0f ms)" % (cmd, " | ".join(lines) or "(rien)", "OK " if good else "ERREUR", dt))
        return lines

    print("port", port)
    ask("!HELLO", "$HELLO F4DISCO v2")
    ask("!PING", "$PONG")
    for k, nom in enumerate(["verte", "orange", "rouge", "bleue"]):
        ask("!LED %d 1" % k, "$LED %d 1" % k); time.sleep(0.25)
    ask("!LEDS", "$LEDS 15")
    for k in range(4):
        ask("!LED %d 0" % k, "$LED %d 0" % k)
    ask("!LED R T", "$LED 2 1"); ask("!LED R T", "$LED 2 0")
    ask("!LEDS 5", "$LEDS 5"); time.sleep(0.3); ask("!LEDS 0", "$LEDS 0")
    ask("!BTN", "$BTN 0")
    ask("!LED 7 1", "$ERR")
    ask("!TRUC", "$ERR commande inconnue")
    ask("ligne sans point d'exclamation")          # ignorée : pas de réponse attendue
    # étape 2 : broches, mesures, calcul, son
    ask("!DOUT PD0 1", "$DOUT PD0 1"); ask("!DOUT PD0 0", "$DOUT PD0 0")
    ask("!DOUT PD12 1", "$ERR broche occupee PD12"); ask("!DOUT PZ9 1", "$ERR broche inconnue")
    ask("!DIN PE5 UP", "$DIN PE5 1"); ask("!DIN PE6 DOWN", "$DIN PE6 0")
    ask("!ADC PC1", "$ADC PC1"); ask("!ADC PD1", "$ERR PD1 sans ADC")
    ask("!PWM PB4 1000 25", "$PWM PB4 1000 25"); ask("!PWM PB0 50 10", "$ERR PB0 : TIM3 deja a 1000 Hz")
    ask("!SERVO PE9 90", "$SERVO PE9 90"); ask("!SERVO PE9 OFF", "$SERVO PE9 OFF"); ask("!PWM PB4 0", "$PWM PB4 0")
    ask("!ACC", "$ACC")
    ask("!MIC 100", "$OK MIC 100"); ask("!MIC 0", "$MIC OFF", wait=0.3)
    ask("!CALC 1 sqrt(3^2+4^2)", "$CALC 1 5"); ask("!CALC 2 x=2 a=3 x*a+sin(pi/2)", "$CALC 2 7")
    ask("!CALC 3 2+*3", "$ERR CALC 3 formule invalide")
    ask("!GEO 4 10 20 9.81", "$GEO 4 2.019"); ask("!GEO 5 2 3 4", "$GEO 5 5 6")
    ask("!VOL 60", "$VOL 60"); ask("!TONE 880 150 50", "$TONE 880 150 50")
    ask("!PCMD 0", "$PCMD")
    ask("!STOP", "$OK STOP")
    # débit : 200 PING de suite
    t0 = time.time(); s.write(b"".join(b"!PING\n" for _ in range(200))); n = 0; buf = b""
    while n < 200 and time.time() - t0 < 5:
        buf += s.read(4096); n = buf.count(b"$PONG")
    print("200 PING -> %d reponses en %.0f ms" % (n, (time.time() - t0) * 1000)); ok += n == 200; fail += n != 200
    if "--btn" in sys.argv:
        print("Appuyez sur le bouton bleu de la F4 (45 s, LED rouge allumee)..."); s.write(b"!LED 2 1\n")
        t0 = time.time(); buf = b""; seen = set()
        while time.time() - t0 < 45 and len(seen) < 2:
            buf += s.read(256)
            for v in (b"$BTN 1", b"$BTN 0"):
                if v in buf: seen.add(v)
        print("bouton :", "appui et relachement vus" if len(seen) == 2 else "vu : %s" % sorted(seen))
        ok += len(seen) == 2; fail += len(seen) != 2
    if "--son" in sys.argv:                   # gamme de do à do, 16 kHz mono, avec le crédit $PCMD
        sr = 16000; smp = []
        for f in (262, 294, 330, 349, 392, 440, 494, 523):
            n = sr // 2; smp += [int(12000 * min(1, i / 400, (n - i) / 400) * math.sin(2 * math.pi * f * i / sr)) for i in range(n)]
        data = struct.pack("<%dh" % len(smp), *smp); pos = 0; credit = 0; pend = []; buf = b""; under = None
        s.write(b"!PCM 16000\n"); t0 = time.time()
        while time.time() - t0 < 10:
            buf += s.read(256)
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1); l = l.decode(errors="replace").strip()
                if l.startswith("$PCM 16000 "): credit = int(l.split()[2])
                elif l.startswith("$PCMD "):
                    if pend: pend.pop(0)
                    credit = int(l.split()[1]) - sum(pend)
                elif l.startswith("$PCM 0 sous-alim"): under = int(l.split()[3])
            if under is not None: break
            if pos < len(data) and credit >= 256 and len(pend) < 32:
                n = min(1024, credit & ~1, len(data) - pos)
                s.write(b"!PCMD %d\n" % n + data[pos:pos + n]); pos += n; credit -= n; pend.append(n)
            elif pos >= len(data) and not pend and time.time() - t0 > 4.8: s.write(b"!PCM 0\n"); pend.append(-1)
        good = pos == len(data) and under is not None and under <= 1
        print("son PCM : %d octets envoyes, sous-alimentations %s -> %s" % (pos, under, "OK" if good else "ERREUR"))
        ok += good; fail += not good
    print("\n%d OK, %d erreurs" % (ok, fail))
    return 0 if not fail else 1

if __name__ == "__main__":
    sys.exit(main())
