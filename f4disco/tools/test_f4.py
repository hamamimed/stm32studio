#!/usr/bin/env python3
"""test_f4.py — essai du firmware f4disco depuis le PC (pyserial).
Brancher la prise micro-USB CN5 de la STM32F4DISCOVERY sur le PC (la carte alimentée par CN1), puis :
    python test_f4.py            (cherche le port 0483:5740 tout seul)
    python test_f4.py COM12      (port donné)
    python test_f4.py --btn      (attend aussi un appui sur le bouton bleu)
"""
import sys, time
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
    ask("!HELLO", "$HELLO F4DISCO v1")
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
    print("\n%d OK, %d erreurs" % (ok, fail))
    return 0 if not fail else 1

if __name__ == "__main__":
    sys.exit(main())
