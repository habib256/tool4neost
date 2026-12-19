#!/usr/bin/env python3
"""disktools.py -- outils de disquette (touche F) dans NeoST.

Premier passage : TOSFC demarre de C: (disque hote) ; A: et B: sont des
disquettes jetables.

  - lire B: en image sur C: : octet pour octet la disquette ;
  - formater B: (720 Ko) : le panneau ouvert sur B: la voit vide aussitot
    (GEMDOS a bien ete force a relire), l'image relue passe fsck ;
  - ecrire une image .MSA de C: sur B: : les fichiers apparaissent, la relecture
    est identique a l'image d'origine ;
  - formater B: en 800 Ko (10 secteurs) : l'image
    relue est une disquette de 800 Ko vide qui passe fsck ; un fichier copie
    dessus survit a l'ejection et se retrouve dans l'image de l'hote ;
  - formater B: en 880 Ko : 11 secteurs ne tiennent pas sur une piste avec les
    intervalles de Flopfmt ; TOSFC le dit et n'en fait pas plus ;
  - copier A: sur B: : B: devient A: ; recommencer ecrase la copie (deux
    lecteurs : ce ne peut pas etre la meme disquette).
Second passage, sans C: : TOSFC demarre de A:, la disquette du programme ;
l'ecraser par une image, la formater, copier dessus : refuse, octet pour
octet intacte.
Troisieme passage, un ST a un seul lecteur (--drive-b off), disquettes
changees a chaque demande (commande insert de NeoST) : une disquette peu
remplie passe en une fois sur 520 ST (la source une fois, la cible une
fois) ; une pleine en plusieurs passes sur 520 ST, deux au plus avec 1 Mo ;
la mauvaise disquette au mauvais moment est reconnue et redemandee ; copies
identiques aux sources, sources intactes.
"""
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tosfc import (TOSFC, Checks, DISK, ROOT, scratch, copy_disk,  # noqa: E402
                   hd_with_program, host_read, image, fat12)


def data_disk():
    b = fat12.Builder("720k", serial=0x444154, label="DATA")   # boot distinct du programme
    b.add("HELLO.TXT", b"A data floppy.\r\n")
    b.mkdir("WORK")
    b.add("WORK\\NOTES.TXT", bytes(range(256)) * 40)
    return b.build()


def sample_disk():
    b = fat12.Builder("720k", label="SAMPLE")
    b.add("SAMPLE.TXT", b"Written from an MSA image.\r\n")
    b.add("RANDOM.BIN", bytes((i * 7919) & 0xFF for i in range(50000)))
    return b.build()


def menu(st, button, drive=None):
    st.letter("f")
    d = st.dialog()
    if not d or d[0] != "Floppy":
        raise RuntimeError("no Floppy dialog: %s" % (d,))
    st.letter(button)
    if drive:
        st.letter(drive)


def read_to(st, drive, name):
    menu(st, "r", drive)
    d = st.dialog()
    if d and d[0] == "Read floppy":
        for _ in range(8):
            st.press("BACKSPACE")
        st.type(name)
        st.hit("RETURN")
    st.wait_idle()


def main():
    c = Checks("disktools")
    work = scratch()
    hd = hd_with_program(os.path.join(work, "hd"))
    disk_a = copy_disk(DISK, work, "A.ST")
    disk_b = os.path.join(work, "B.ST")
    data = data_disk()
    open(disk_b, "wb").write(data)
    sample = sample_disk()
    open(os.path.join(hd, "SAMPLE.MSA"), "wb").write(fat12.msa(sample))
    a_before = open(disk_a, "rb").read()

    # FDC au rythme reel : le plus proche du materiel. (Le defaut --fastfdc
    # de bench/repro/fastfdc_format.py est corrige dans NeoST depuis 31c814a.)
    st = TOSFC(disk=disk_a, diskb=disk_b, gemdos=hd, fastfdc=False)
    try:
        st.boot()
        st.go(0, "C:\\")
        st.go(1, "A:\\")

        # ---- disquette -> image ----
        read_to(st, "b", "DISK.ST")
        c.check(st.dialog() is None, "reading B: gives no error (%s)" % st.dialog_text().replace("\n", " | "))
        c.check(host_read(hd, "C:\\DISK.ST") == data, "B: read to C:\\DISK.ST byte for byte")
        c.check("DISK.ST" in st.panel(0)["entries"], "the image shows up in the other panel")

        # ---- formatage, vu aussitot par GEMDOS ----
        st.go(1, "B:\\")
        c.check("HELLO.TXT" in st.panel(1)["entries"], "B: lists its files before formatting")
        menu(st, "f", "b")
        st.hit("RETURN")                         # 720K
        d = st.dialog()
        c.check(d and d[0] == "Format" and "Everything on it is lost." in d[1],
                "format asks for confirmation (%s)" % (d,))
        st.letter("f")
        st.wait_idle()
        c.check(st.dialog() is None, "format gives no error (%s)" % st.dialog_text().replace("\n", " | "))
        c.check(st.panel(1)["path"] == "B:\\" and st.panel(1)["entries"] == [],
                "the panel on B: is empty right after (%s)" % st.panel(1)["entries"])
        st.focus(1)
        read_to(st, "b", "FMT.ST")
        fmt = host_read(hd, "C:\\FMT.ST")
        img = fat12.Image(fmt) if fmt else None
        c.check(img is not None and not img.fsck() and img.spt == 9 and img.heads == 2,
                "the formatted floppy is a clean 720 KB FAT12 disk")
        c.check(img is not None and [p for p, e in img.walk()] == [], "and it is empty")
        c.check(fmt and fmt[8:11] != data[8:11], "with a new serial number")

        # ---- image .MSA -> disquette ----
        st.focus(0)
        st.select(0, "SAMPLE.MSA")
        menu(st, "w", "b")
        d = st.dialog()
        c.check(d and d[0] == "Write floppy" and "Everything on that floppy is replaced." in d[1],
                "writing asks for confirmation (%s)" % (d,))
        st.letter("w")
        st.wait_idle()
        c.check(st.dialog() is None, "writing gives no error (%s)" % st.dialog_text().replace("\n", " | "))
        c.check(sorted(st.panel(1)["entries"]) == ["RANDOM.BIN", "SAMPLE.TXT"],
                "B: shows the image's files (%s)" % st.panel(1)["entries"])
        st.focus(1)
        read_to(st, "b", "BACK.ST")
        c.check(host_read(hd, "C:\\BACK.ST") == sample, "B: read back equals the MSA image")

        # ---- 10 secteurs par piste ----
        menu(st, "f", "b")
        st.hit("RIGHT")                          # 800K
        st.hit("RETURN")
        st.letter("f")
        st.wait_idle()
        c.check(st.dialog() is None, "800 KB: format gives no error (%s)"
                % st.dialog_text().replace("\n", " | "))
        read_to(st, "b", "FMT800.ST")
        fmt = host_read(hd, "C:\\FMT800.ST")
        img = fat12.Image(fmt) if fmt else None
        c.check(img is not None and len(fmt) == 819200 and not img.fsck()
                and img.spt == 10 and img.heads == 2 and [p for p, e in img.walk()] == [],
                "800 KB: the floppy reads back as a clean, empty 800 KB disk")
        # Relire par l'Atari ne suffit pas : NeoST <= 0.7.9 gardait ces pistes
        # en memoire et les perdait a l'ejection.
        st.select(0, "SAMPLE.MSA")
        st.letter("c")
        st.hit("RETURN")
        st.wait_idle()
        c.check(st.dialog() is None, "800 KB: a file is copied and verified (%s)"
                % st.dialog_text().replace("\n", " | "))
        st.cmd("eject B")
        st.run(100)
        st.insert("B", disk_b)
        st.run(100)
        st.go(1, "B:\\")
        c.check(st.panel(1)["entries"] == ["SAMPLE.MSA"],
                "800 KB: the file is still there after eject and insert (%s)" % st.panel(1)["entries"])
        img = image(disk_b)
        c.check(os.path.getsize(disk_b) == 819200
                and img.fsck() == [] and img.read("A:\\SAMPLE.MSA") == host_read(hd, "C:\\SAMPLE.MSA"),
                "800 KB: the host image is a clean 800 KB disk holding the same bytes")

        # ---- geometrie refusee par le lecteur ----
        menu(st, "f", "b")
        st.hit("RIGHT")
        st.hit("RIGHT")                          # 880K
        st.hit("RETURN")
        st.letter("f")
        st.wait_idle()
        d = st.dialog()
        c.check(d and "Floppy not formatted" in d[1] and "incomplete" in " ".join(d[1]),
                "880 KB does not fit on a track: the error is shown (%s)" % (d,))
        st.hit("RETURN")

        # ---- copie A: -> B: ----
        menu(st, "d")
        st.letter("a")                           # A: to B:
        d = st.dialog()
        c.check(d and d[0] == "Disk copy" and "From drive A: to drive B:" in d[1],
                "disk copy names both drives (%s)" % (d,))
        st.letter("d")
        st.wait_idle()
        c.check(st.dialog() is None, "copy gives no error (%s)" % st.dialog_text().replace("\n", " | "))
        c.check("READ_ME.TXT" in st.panel(1)["entries"], "B: now lists the program disk's files")
        # Deux lecteurs : la cible peut etre une ancienne copie, on l'ecrase.
        menu(st, "d")
        st.letter("a")
        st.letter("d")
        st.wait_idle()
        c.check(st.dialog() is None, "copying again onto the copy works (%s)"
                % st.dialog_text().replace("\n", " | "))
    finally:
        st.close()
    c.check(open(disk_a, "rb").read() == a_before, "the source floppy A: is unchanged byte for byte")
    c.check(open(disk_b, "rb").read() == a_before, "B: is an exact copy of A:")
    program_disk(c, work)
    single_drive(c, work)
    shutil.rmtree(work, ignore_errors=True)
    return c.done()


def program_disk(c, work):
    """Sans C: : TOSFC demarre du dossier AUTO de A:, qui est donc la
    disquette du programme. L'ecraser, la formater ou copier dessus : refuse."""
    disk_a = copy_disk(DISK, work, "PROG.ST")
    before = open(disk_a, "rb").read()
    b = fat12.Builder("720k", label="IMAGES")
    b.add("SAMPLE.MSA", fat12.msa(sample_disk()))
    disk_b = os.path.join(work, "IMAGES.ST")
    open(disk_b, "wb").write(b.build())
    st = TOSFC(disk=disk_a, diskb=disk_b, fastfdc=False)
    try:
        st.boot(frames=30000)
        st.go(0, "B:\\")
        st.select(0, "SAMPLE.MSA")
        menu(st, "w", "a")
        st.letter("w")
        st.wait_idle()
        d = st.dialog()
        c.check(d and "This is the TOS File Cmd disk" in " ".join(d[1]),
                "writing an image over the program disk is refused (%s)" % (d,))
        st.hit("RETURN")
        menu(st, "f", "a")
        st.hit("RETURN")
        st.letter("f")
        st.wait_idle()
        d = st.dialog()
        c.check(d and "This is the TOS File Cmd disk" in " ".join(d[1]),
                "formatting the program disk is refused (%s)" % (d,))
        st.hit("RETURN")
        menu(st, "d")
        st.letter("b")                           # B: to A:
        st.letter("d")
        st.wait_idle()
        d = st.dialog()
        c.check(d and "This is the TOS File Cmd disk" in " ".join(d[1]),
                "copying onto the program disk is refused (%s)" % (d,))
        st.hit("RETURN")
    finally:
        st.close()
    c.check(open(disk_a, "rb").read() == before, "the program disk is unchanged byte for byte")


def full_disk():
    """Une disquette pleine : la zone de donnees remplie d'octets sans
    repetition (rien a compresser), secteur de boot et FAT intacts."""
    img = bytearray(data_disk())
    data0 = (1 + 2 * 5 + 7) * 512                # boot, deux FAT, repertoire racine
    x = 12345
    for i in range(data0, len(img)):
        x = (x * 1103515245 + 12345) & 0xFFFFFFFF
        img[i] = (x >> 16) & 0xFF
    return bytes(img)


def swap_copy(c, work, label, source, mem, trick=()):
    """Copie A: -> A: sur un ST a un lecteur. Les disquettes sont changees a
    chaque demande ; pour chaque sorte de trick ("SOURCE", "TARGET"), on
    laisse une fois la mauvaise disquette. Rend le nombre de demandes."""
    hd = hd_with_program(os.path.join(work, "hd-" + label))
    src = os.path.join(work, label + "-SRC.ST")
    tgt = os.path.join(work, label + "-TGT.ST")
    open(src, "wb").write(source)
    t = fat12.Builder("720k", serial=0x0A0B0C, label="TARGET")
    t.add("OLD.TXT", b"to be replaced\r\n")
    open(tgt, "wb").write(t.build())
    st = TOSFC(disk=src, gemdos=hd, fastfdc=False, mem=mem, extra=("--drive-b", "off"))
    asks = {"SOURCE": 0, "TARGET": 0}
    refused = {"SOURCE": False, "TARGET": False}
    try:
        st.boot()
        c.check(st.word(0x4A6) == 1, "%s: one drive, _nflops = 1" % label)
        st.go(0, "C:\\")
        menu(st, "d")
        d = st.dialog()
        c.check(d and d[0] == "Disk copy" and "From drive A: to drive A:" in d[1],
                "%s: the copy goes from A: to A: (%s)" % (label, d))
        st.letter("d")
        pending = list(trick)
        tricked = None
        mounted = src
        for _ in range(80):
            st.wait_idle()
            boxes = [b for b in st.dialogs() if b[0] == "Disk copy"]
            if not boxes:
                break
            text = " ".join(boxes[0][1])
            kind = "SOURCE" if "SOURCE" in text else "TARGET"
            if tricked == kind:                  # la meme demande revient
                refused[kind] = ("That is the source floppy" in text if kind == "TARGET"
                                 else "That is not the source floppy" in text)
                tricked = None
            else:
                asks[kind] += 1
            want = src if kind == "SOURCE" else tgt
            # La mauvaise disquette, une fois, a partir de la 2e demande de
            # source (la 1re trouve deja la source) ou a la 1re de cible.
            if kind in pending and not tricked and (kind == "TARGET" or asks[kind] >= 2):
                pending.remove(kind)
                want = tgt if kind == "SOURCE" else src
                tricked = kind
            if want != mounted:
                st.insert("A", want)
                mounted = want
            st.run(40)                           # le TOS voit le changement
            st.hit("RETURN")
        c.check(st.dialog() is None, "%s: the copy ends without error (%s)"
                % (label, st.dialog_text().replace("\n", " | ")))
        for kind in trick:
            c.check(refused[kind], "%s: the wrong floppy as %s is refused and asked again"
                    % (label, kind.lower()))
    finally:
        st.close()
    c.check(open(src, "rb").read() == source, "%s: the source is unchanged byte for byte" % label)
    c.check(open(tgt, "rb").read() == source, "%s: the target is an exact copy" % label)
    return asks


def single_drive(c, work):
    """Un seul lecteur : TOSFC demande tour a tour la source et la cible, et
    reconnait chacune a son secteur de boot (numeros de serie differents,
    comme deux vraies disquettes formatees). Les pistes attendent en memoire
    compressees sans perte : une disquette peu remplie passe en une fois."""
    asks = swap_copy(c, work, "520 ST, sparse floppy", data_disk(), "512k", trick=("TARGET",))
    c.check(asks == {"SOURCE": 1, "TARGET": 1},
            "520 ST, sparse floppy: one pass, the source once, the target once (%s)" % asks)
    full = full_disk()
    asks = swap_copy(c, work, "520 ST, full floppy", full, "512k", trick=("SOURCE",))
    c.check(asks["SOURCE"] == asks["TARGET"] and asks["TARGET"] <= 6,
            "520 ST, full floppy: %d passes (720 KB of data, ~150 KB free)" % asks["TARGET"])
    asks = swap_copy(c, work, "1 MB ST, full floppy", full, "1m")
    c.check(asks["TARGET"] <= 2, "1 MB ST, full floppy: %d pass(es)" % asks["TARGET"])


if __name__ == "__main__":
    sys.exit(main())
