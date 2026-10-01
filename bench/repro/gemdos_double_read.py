#!/usr/bin/env python3
"""gemdos_double_read.py -- reproduction pour NeoST : un Fread du disque
GEMDOS hote (--gemdos) execute deux fois pour un seul trap #1.

Scenario (celui de bench/disktools.py, FDC au rythme reel) : TOSFC demarre
de C:, lit la disquette B: (720 Ko, presque vide) en image C:\\DISK.ST, puis
relit l'image pour la comparer (option Verify).

Attendu : aucune erreur. L'image ecrite est exacte (Verify desactive, elle
est identique a la disquette octet pour octet), et 23 Fread de 32 Ko
suffisent a la relire.

Obtenu, selon le minutage : "Verify failed: copy differs". Une trace
d'instructions (--trace) montre 22 trap #1 Fread dans sys_read, et TOSFC
recoit 21 x 32768 + 16384 octets ; NEOST_GEMDOS_TRACE montre que l'hote en a
servi 23 (22 x 32768 + 16384) : un des Fread a ete execute deux fois, son
premier resultat perdu, le pointeur du fichier avance de 32 Ko de trop.
Les blocs sautes sont des zeros, d'ou la seule difference visible : la
longueur. Sensible au minutage : un idle avant RETURN, ou quelques
instructions de plus ou de moins ailleurs dans TOSFC, font disparaitre le
symptome (TOSFC 0.4.0 ne le declenche pas ; la version qui ajoute
TOSFCGEM.PRG, si). Le defaut --fastfdc de fastfdc_format.py (« une longueur
lue juste avant vaut autre chose en memoire ») pourrait etre le meme.

Corrige dans NeoST 31c814a (2026-10-01) : l'opcode magique de la cartouche
etait traite avant qu'une interruption en attente soit prise, puis rejoue
au retour (rte). Ce script doit desormais rester sans erreur.

TOSFC fait ce qu'il doit : la relecture detecte la difference, le fichier
cree est supprime.

    python3 bench/repro/gemdos_double_read.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from disktools import (TOSFC, DISK, scratch, copy_disk, hd_with_program,  # noqa: E402
                       data_disk, menu)


def run(verify):
    work = scratch()
    hd = hd_with_program(os.path.join(work, "hd"))
    disk_a = copy_disk(DISK, work, "A.ST")
    disk_b = os.path.join(work, "B.ST")
    data = data_disk()
    open(disk_b, "wb").write(data)
    st = TOSFC(disk=disk_a, diskb=disk_b, gemdos=hd, fastfdc=False)
    try:
        st.boot()
        st.go(0, "C:\\")
        st.go(1, "A:\\")
        if not verify:
            st.letter("o")
            st.letter("v")
            st.hit("ESC")
        menu(st, "r", "b")
        for _ in range(8):
            st.press("BACKSPACE")
        st.type("DISK.ST")
        st.hit("RETURN")
        st.wait_idle()
        d = st.dialog()
        img = os.path.join(hd, "DISK.ST")
        same = os.path.exists(img) and open(img, "rb").read() == data
        print("verify %s: dialog=%s, image exact=%s" % ("on " if verify else "off", d, same))
    finally:
        st.close()


if __name__ == "__main__":
    run(False)
    run(True)
