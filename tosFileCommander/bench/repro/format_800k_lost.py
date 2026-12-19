#!/usr/bin/env python3
"""format_800k_lost.py -- defaut de NeoST 0.7.9, corrige dans ses sources le
2026-12-19 : un fichier ecrit sur une
disquette formatee en 800 Ko disparait a l'ejection.

TOSFC formate B:, y copie C:\\PAYLOAD.TXT et relit la copie. On ejecte la
disquette, on la remet, on relit B:. Temoin : le meme parcours en 720 Ko.

    python3 bench/repro/format_800k_lost.py

Attendu : PAYLOAD.TXT present dans les deux cas. Sort avec 1 si un fichier
verifie par l'Atari a disparu. Voir docs/LETTRE-NEOST.md.
"""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from disktools import data_disk, menu  # noqa: E402
from tosfc import TOSFC, DISK, copy_disk, fat12, hd_with_program, scratch  # noqa: E402


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()[:12]


def play(label, rights):
    work = scratch()
    hd = hd_with_program(os.path.join(work, "hd"))
    with open(os.path.join(hd, "PAYLOAD.TXT"), "wb") as f:
        f.write(b"precious\r\n" * 200)
    disk_b = os.path.join(work, "B.ST")
    with open(disk_b, "wb") as f:
        f.write(data_disk())
    before = sha(disk_b)
    st = TOSFC(disk=copy_disk(DISK, work), diskb=disk_b, gemdos=hd, fastfdc=False)
    try:
        st.boot()
        st.go(0, "C:\\")
        st.go(1, "B:\\")
        menu(st, "f", "b")
        for _ in range(rights):
            st.hit("RIGHT")
        st.hit("RETURN")
        st.letter("f")
        st.wait_idle()
        fmt = st.dialog()
        st.select(0, "PAYLOAD.TXT")
        st.letter("c")
        st.hit("RETURN")
        st.wait_idle()
        copy, seen = st.dialog(), st.panel(1)["entries"]
        st.cmd("eject B")
        st.run(100)
        st.insert("B", disk_b)
        st.run(100)
        st.focus(1)
        st.letter("l")
        st.select(1, "B:")
        st.hit("RETURN")
        again = st.panel(1)["entries"]
    finally:
        st.close()
    data = open(disk_b, "rb").read()
    print("%s: format error %s, verified copy error %s" % (label, fmt, copy))
    print("    B: after the copy        %s" % seen)
    print("    B: after eject + insert  %s" % again)
    print("    host file: %d bytes, %s, files %s"
          % (len(data), "UNCHANGED" if sha(disk_b) == before else "written",
             [p for p, _ in fat12.Image(data).walk()]))
    return "PAYLOAD.TXT" in seen and "PAYLOAD.TXT" not in again


if __name__ == "__main__":
    lost = [label for label, rights in (("720 KB", 0), ("800 KB", 1)) if play(label, rights)]
    print("LOST: " + ", ".join(lost) if lost else "nothing lost")
    sys.exit(1 if lost else 0)
