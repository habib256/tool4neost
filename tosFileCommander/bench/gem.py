#!/usr/bin/env python3
"""gem.py -- la version GEM : TOSFCGEM.PRG dans une fenetre du bureau d'EmuTOS.

La disquette est celle de `make disk`, sans AUTO\\ et avec un EMUDESK.INF qui
demarre le bureau dans la bonne resolution et lance TOSFCGEM.PRG tout seul
(ligne #Z).
On verifie :
  - moyenne resolution couleur : la fenetre montre **chaque point** de la
    grille de TOSFC (memoire video relue, police de la ROM, couleurs du
    bureau), 22 lignes sous la barre de menus ;
  - les menus a la souris (Panel > Drives, Tools > Keys and help), muets
    pendant une boite de dialogue (Delete ouvert : rien ne se passe) ;
  - un clic dans la fenetre choisit une entree ;
  - une copie A: -> C: relue octet pour octet ;
  - une image plein ecran en basse resolution, puis retour : resolution du
    bureau, fenetre redessinee au point pres ;
  - disquette protegee en ecriture : alerte de l'AES, erreur signalee,
    image intacte au bit pres ;
  - Q : retour au bureau, sans plantage, dans la resolution du bureau ;
  - haute resolution monochrome : fenetre au point pres, aide en deux pages ;
  - basse resolution : alerte, et le programme s'en va proprement.
"""
import hashlib
import os
import stat
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from neost import ROM  # noqa: E402
from tosfc import TOSFC, Checks, DISK, ROOT, scratch, host_read, image, fat12  # noqa: E402

sys.path.insert(0, os.path.join(ROOT, "tools"))
import mkdisk  # noqa: E402
import stpic  # noqa: E402

GEM_PRG = os.path.join(ROOT, "build", "TOSFCGEM.PRG")
GEM_SYM = os.path.join(ROOT, "build", "gem", "tosfc.sym")
TOS_PRG = os.path.join(ROOT, "build", "TOSFC.PRG")

# Couleurs : stylo VDI de texte et de fond par attribut (screen_gem.c), et
# le registre de palette de chaque stylo en moyenne resolution.
ATT_PEN = [0x01, 0x01, 0x02, 0x10, 0x20, 0x31, 0x10, 0x02, 0x10, 0x02]
ATT_MONO_REV = [0, 0, 0, 1, 1, 0, 1, 0, 1, 0]
PEN_REG_MEDIUM = {0: 0, 1: 3, 2: 1, 3: 2}


def emudesk(rez):
    """rez : None (basse, par defaut en couleur), 1 (moyenne) ou 2 (haute)."""
    lines = ["#R 01"]
    if rez is not None:
        lines.append("#E 1A E0 FF %02X 60" % rez)
    lines += ["#Z 01 A:\\TOSFCGEM.PRG@",
              "#M 00 00 00 FF A FLOPPY DISK@ @",
              "#F FF 07 @ *.*@", "#N FF 07 @ *.*@", "#D FF 02 @ *.*@",
              "#G 06 FF A:\\TOSFCGEM.PRG@ @",
              "#G 06 FF *.PRG@ @"]
    return ("\r\n".join(lines) + "\r\n").encode("ascii")


def desktops(rez):
    """Le fichier de bureau de chaque TOS : EmuTOS, 1.04 et 1.62, 2.06. La
    ligne #E d'Atari finit par la resolution : 1 basse, 2 moyenne, 3 haute."""
    atari = emudesk(None).replace(b"#R 01", b"#E 9B %02X" % {None: 1, 1: 2, 2: 3}[rez])
    return {"EMUDESK.INF": emudesk(rez), "DESKTOP.INF": atari, "NEWDESK.INF": atari}


def rom_version():
    rom = open(ROM, "rb").read(0x30)
    return 0xFFFF if rom[0x2C:0x30] == b"ETOS" else rom[2] << 8 | rom[3]


def gem_disk(work, rez, name):
    """La disquette publiee, refaite avec son EMUDESK.INF. Elle doit porter
    les programmes construits (sinon les symboles seraient faux)."""
    pub = fat12.Image(open(DISK, "rb").read())
    if pub.read("A:\\TOSFCGEM.PRG") != open(GEM_PRG, "rb").read():
        raise SystemExit("%s is older than build/TOSFCGEM.PRG: run make disk" % DISK)
    version = os.path.basename(DISK)[len("TOSFC-"):-len(".st")]
    img = mkdisk.build(version, open(TOS_PRG, "rb").read(), "720k",
                       os.path.join(ROOT, "build"), extra=desktops(rez),
                       auto=False)
    path = os.path.join(work, name)
    with open(path, "wb") as f:
        f.write(img)
    return path


def crashed(st):
    return st.long(0x380) == 0x12345678


def boot(st, frames=9000):
    """Le bureau, puis TOSFCGEM.PRG lance par la ligne #Z."""
    st.boot(frames)
    st.home_mouse()


class GemST(TOSFC):
    def __init__(self, **kw):
        super().__init__(symbols=GEM_SYM, **kw)
        self.mx = self.my = 0

    def home_mouse(self):
        """Le pointeur dans le coin en bas a droite, sur le cadre de la
        fenetre : il ne cache aucun point de la grille, et le chemin vers le
        coin (vers le bas, vers la droite) ne traverse pas la barre de menus."""
        self.mouse(3000, 3000)
        self.mx, self.my = self.var("gem_scr_w") - 1, self.var("gem_scr_h") - 1

    def move_to(self, x, y, buttons=0):
        self.mouse(x - self.mx, y - self.my, buttons)
        self.mx, self.my = x, y

    def click_at(self, x, y, right=False):
        self.move_to(x, y)
        self.mouse(0, 0, 2 if right else 1, frames=4)     # bit 0 gauche, bit 1 droit
        self.mouse(0, 0, 0, frames=4)

    def menu(self, title_x, item):
        """Ouvre un menu (survol du titre) et clique l'entree item (0..)."""
        hbar = self.var("gem_dy")               # haut du bureau = bas de la barre
        ch = 16 if self.var("scr_cell_h") == 16 else 8
        self.move_to(title_x, hbar // 2)
        self.run(20)
        self.click_at(title_x + 8, hbar + 1 + item * ch + ch // 2)
        self.idle()
        self.home_mouse()

    def cell_xy(self, cx, cy):
        ch = self.var("scr_cell_h")
        return self.var("gem_wx") + cx * 8 + 3, self.var("gem_wy") + cy * ch + ch // 2

    def window_mismatches(self):
        """Points de la zone de travail qui different de la grille."""
        rows, ch, mono = self.var("scr_rows"), self.var("scr_cell_h"), self.var("scr_mono")
        wx, wy, ww = self.var("gem_wx"), self.var("gem_wy"), self.var("gem_ww")
        font = self.peek(self.sym("scr_font"), 4096)
        chars = self.peek(self.sym("scr_chr"), 25 * 80)
        att = self.attrs()
        vram = self.peek(self.long(0x44E), 32000)
        bad = 0
        for y in range(rows):
            for x in range(80):
                c, a = chars[y * 80 + x], att[y * 80 + x]
                if mono:
                    fg, bg = (0, 1) if ATT_MONO_REV[a] else (1, 0)
                else:
                    fg, bg = PEN_REG_MEDIUM[ATT_PEN[a] & 15], PEN_REG_MEDIUM[ATT_PEN[a] >> 4]
                for r in range(ch):
                    g = font[c * 16 + r]
                    py = wy + y * ch + r
                    for b in range(8):
                        px = wx + x * 8 + b
                        if px >= wx + ww:
                            continue
                        want = fg if (g >> (7 - b)) & 1 else bg
                        if mono:
                            got = (vram[py * 80 + px // 8] >> (7 - px % 8)) & 1
                        else:
                            w = py * 160 + (px // 16) * 4
                            bit = 15 - px % 16
                            p0 = (vram[w] << 8 | vram[w + 1]) >> bit & 1
                            p1 = (vram[w + 2] << 8 | vram[w + 3]) >> bit & 1
                            got = p0 | p1 << 1
                        if got != want:
                            bad += 1
        return bad


def medium(c, work):
    hd = os.path.join(work, "hd")
    os.makedirs(hd, exist_ok=True)
    disk = gem_disk(work, 1, "MED.ST")
    # Avec un disque C:, EmuTOS demarre de C: et y lit son EMUDESK.INF.
    for name, inf in desktops(1).items():
        with open(os.path.join(hd, name), "wb") as f:
            f.write(inf)
    st = GemST(disk=disk, gemdos=hd)
    try:
        boot(st)
        c.check(st.peek(0x44C, 1)[0] == 1 and st.var("scr_mono") == 0,
                "medium: the desktop runs in medium resolution")
        c.check(st.var("gem_wh") > 0, "medium: TOSFCGEM.PRG opened its window")
        c.check(st.rows() == 22, "medium: 22 rows fit under the menu bar (%d)" % st.rows())
        c.check(st.var("gem_wy") > st.var("gem_dy"), "medium: the window is below the menu bar")
        left = st.panel(0)
        c.check(left["path"] == "A:\\" and "TOSFCGEM.PRG" in left["entries"],
                "medium: left panel lists A:\\ (%s)" % left["entries"])
        c.check(st.text().splitlines()[21].startswith("?Help"), "medium: key bar on the last row")
        c.check(st.window_mismatches() == 0, "medium: every point of the window shows the grid")

        # ---- menus ----
        st.menu(130, 2)                          # Panel > Drives
        c.check(st.panel(0)["path"] == "Drives", "menu Panel > Drives lists the drives")
        st.menu(186, 5)                          # Tools > Keys and help
        c.check("TOS File Cmd 0." in st.text() and "More" in st.text(),
                "menu Tools > Keys and help shows page 1 of the help")
        st.hit("SPACE")
        c.check("Press any key" in st.text(), "the help goes on to page 2")
        st.hit("SPACE")
        c.check("Press any key" not in st.text(), "and closes")

        # ---- clic dans la fenetre ----
        st.go(0, "A:\\DEMO\\TEXTS\\")
        names = st.panel(0)["entries"]
        i = names.index("SHORT.TXT")
        st.click_at(*st.cell_xy(5, 2 + i))
        st.idle()
        st.home_mouse()
        p = st.panel(0)
        c.check(p["entries"][p["cursor"]] == "SHORT.TXT", "a click selects SHORT.TXT")

        # ---- menu muet pendant une boite ----
        st.letter("d")
        c.check(st.dialog() and st.dialog()[0] == "Delete", "D asks before deleting")
        st.menu(130, 2)                          # Panel > Drives : ignore
        d = st.dialog()
        c.check(d and d[0] == "Delete" and st.panel(0)["path"] == "A:\\DEMO\\TEXTS\\",
                "the menu does nothing while a dialog is open")
        st.hit("ESC")
        c.check(st.dialog() is None and image(disk).read("A:\\DEMO\\TEXTS\\SHORT.TXT"),
                "ESC cancels, SHORT.TXT is still there")

        # ---- copie verifiee ----
        st.go(1, "C:\\")
        st.select(0, "SHORT.TXT")
        st.letter("c")
        d = st.dialog()
        c.check(d and d[0] == "Copy", "C asks before copying")
        st.hit("RETURN")
        st.wait_idle()
        c.check(host_read(hd, "C:\\SHORT.TXT") == image(disk).read("A:\\DEMO\\TEXTS\\SHORT.TXT"),
                "SHORT.TXT copied to C: byte for byte")
        c.check("SHORT.TXT" in st.panel(1)["entries"], "the right panel shows the copy")

        # ---- image plein ecran ----
        st.go(0, "A:\\DEMO\\PICTURES\\")
        st.select(0, "TESTCARD.PI1")
        st.press("RETURN")
        st.until(lambda: st.peek(0x44C, 1)[0] == 0)
        st.run(20)
        res, pal, bm = stpic.decode("TESTCARD.PI1", image(disk).read("A:\\DEMO\\PICTURES\\TESTCARD.PI1"))
        c.check(res == 0 and st.peek(st.long(0x44E), 32000) == bm,
                "a low-resolution picture takes the whole screen, bitmap exact")
        st.press("ESC")
        st.run(100)
        st.idle()
        st.home_mouse()
        st.run(20)
        c.check(st.peek(0x44C, 1)[0] == 1, "ESC: back to the desktop's medium resolution")
        c.check(st.window_mismatches() == 0, "the window is redrawn, point for point")

        # ---- quitter ----
        st.letter("q")
        c.check(st.dialog() and st.dialog()[0] == "Quit", "Q asks before quitting")
        st.press("RETURN")
        st.run(300)
        c.check(not st.running(), "TOSFCGEM.PRG has returned to the desktop")
        c.check(not crashed(st) and st.peek(0x44C, 1)[0] == 1,
                "no crash, the desktop keeps its resolution")
    finally:
        st.close()


def protected(c, work):
    """Disquette protegee en B: : c'est l'alerte de l'AES qui la signale."""
    disk = gem_disk(work, 1, "WP-A.ST")
    wp = os.path.join(work, "WP-B.ST")
    b = fat12.Builder("360k", label="LOCKED")
    b.add("KEEP.TXT", b"untouched\r\n")
    with open(wp, "wb") as f:
        f.write(b.build())
    os.chmod(wp, stat.S_IRUSR | stat.S_IRGRP | stat.S_IROTH)
    before = hashlib.sha256(open(wp, "rb").read()).hexdigest()
    st = GemST(disk=disk, diskb=wp)
    try:
        boot(st)
        st.go(1, "B:\\")
        st.go(0, "A:\\DEMO\\TEXTS\\")
        st.select(0, "SHORT.TXT")
        st.letter("c")
        st.press("RETURN")
        # L'alerte de l'AES. Bouton par defaut : Cancel sous EmuTOS, Retry
        # sous les TOS d'Atari, ou l'on clique donc sur Cancel (a gauche).
        err = None
        for _ in range(6):
            st.run(150)
            d = st.dialog()
            if d and d[0] == "Error":
                err = d
                break
            if st.emutos():
                st.press("RETURN")
            else:
                st.move_to(280, 127)
                st.run(20)           # l'AES suit le pointeur avec retard
                st.click_at(280, 127)
                st.run(60)
                st.home_mouse()
        c.check(err is not None and "write-protected" in " ".join(err[1]),
                "write-protected B: : the copy reports it (%s)" % (err,))
        st.hit("RETURN")
        c.check("SHORT.TXT" not in st.panel(1)["entries"], "nothing appears on B:")
        st.letter("q")
        st.press("RETURN")
        st.run(200)
        c.check(not st.running() and not crashed(st), "quits cleanly afterwards")
    finally:
        st.close()
    c.check(hashlib.sha256(open(wp, "rb").read()).hexdigest() == before,
            "write-protected image unchanged, byte for byte")


def mono(c, work):
    st = GemST(disk=gem_disk(work, 2, "MONO.ST"), mono=True)
    try:
        boot(st)
        c.check(st.var("scr_mono") == 1 and st.rows() == 22,
                "mono: high resolution, 22 rows of 16 points (%d)" % st.rows())
        c.check(st.window_mismatches() == 0, "mono: every point of the window shows the grid")
        st.letter("q")
        st.press("RETURN")
        st.run(300)
        c.check(not st.running() and not crashed(st), "mono: back to the desktop")
    finally:
        st.close()


def low(c, work):
    st = GemST(disk=gem_disk(work, None, "LOW.ST"))
    try:
        waited = 0
        while not st.running() and waited < 6000:
            st.run(50)
            waited += 50
        st.run(300)
        c.check(st.running() and st.var("gem_wh") < 0,
                "low resolution: no window, an alert instead")
        st.press("RETURN")
        st.run(300)
        c.check(not st.running() and not crashed(st), "low resolution: OK leaves cleanly")
    finally:
        st.close()


def main():
    c = Checks("gem")
    if rom_version() < 0x104:
        # Ces TOS ne lancent pas de programme GEM au demarrage (ligne #Z).
        print("skipped: TOS %x cannot autostart a GEM program" % rom_version())
        return c.done()
    work = scratch()
    medium(c, work)
    protected(c, work)
    mono(c, work)
    low(c, work)
    return c.done()


if __name__ == "__main__":
    sys.exit(main())
