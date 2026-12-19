/*
 * screen_gem.c -- l'ecran texte de TOSFC dans une fenetre GEM.
 *
 * La meme grille que la version TOS (screen.c), dessinee par le VDI : pour
 * chaque ligne a refaire, les glyphes sont poses dans un tampon d'un plan
 * (scr_font), puis vrt_cpyfm le copie dans la fenetre, une fois par suite de
 * cellules du meme attribut, avec les couleurs de cet attribut. Le VDI ne
 * decoupe pas les copies raster : on decoupe soi-meme contre la liste des
 * rectangles visibles de la fenetre (un accessoire peut la recouvrir).
 *
 * La resolution et la palette du bureau ne changent pas : 80 colonnes de
 * 8 points demandent 640 points de large (moyenne ou haute resolution).
 * Le nombre de lignes (scr_rows) est celui qui tient sous la barre de menus.
 * Le cadre de la fenetre prend un point de chaque cote : de la derniere
 * colonne, les deux derniers points (vides dans la police) sont caches.
 *
 * Les visionneuses d'images prennent tout l'ecran comme dans la version TOS,
 * l'AES bloque (wind_update) et la souris cachee ; en revenant, form_dial
 * fait redessiner le bureau et toutes les fenetres.
 */
#include "screen.h"
#include "scrint.h"
#include "gem.h"
#include "gemwin.h"
#include "tos.h"
#include "libc.h"

short gem_ap = -1;
short gem_wh = -1;
short gem_wx, gem_wy, gem_ww, gem_wh_px;       /* zone de travail */
short gem_dx, gem_dy, gem_dw, gem_dh;           /* bureau (sous les menus) */
short gem_scr_w, gem_scr_h;

static short vdi_h;
static MFDB screen_mfdb;
static MFDB row_mfdb;
static unsigned char rowbuf[16 * SCR_COLS] __attribute__((aligned(2)));
static short gfx;                               /* visionneuse plein ecran */
static short gfx_rez = -1;
static short gfx_pal[16];
static short pens;                              /* couleurs du VDI */
static const char win_name[] = " TOS File Cmd ";

#define WKIND (W_NAME | W_CLOSER | W_MOVER)

/* Stylos VDI de texte (bits bas) et de fond (bits hauts) par attribut, sur
 * la palette du bureau : 0 blanc, 1 noir, 2 rouge, 3 vert par defaut. */
static const unsigned char att_pen[A_COUNT] = {
    0x01,   /* A_NORMAL : noir sur blanc */
    0x01,   /* A_FRAME */
    0x02,   /* A_TAG : rouge sur blanc */
    0x10,   /* A_CURSOR : blanc sur noir */
    0x20,   /* A_CURTAG : blanc sur rouge */
    0x31,   /* A_DIALOG : noir sur vert */
    0x10,   /* A_DLGSEL : blanc sur noir */
    0x02,   /* A_BARKEY : rouge sur blanc */
    0x10,   /* A_BARTXT : blanc sur noir */
    0x02,   /* A_TITLE : rouge sur blanc */
};
/* Deux couleurs : 1 = inverse video, comme la version TOS en monochrome. */
static const unsigned char att_mono_rev[A_COUNT] = {
    0, 0, 0, 1, 1, 0, 1, 0, 1, 0
};

static void pens_of(int at, short *fg, short *bg)
{
    if (pens < 4) {
        int rev = att_mono_rev[at];
        *fg = rev ? 0 : 1;
        *bg = rev ? 1 : 0;
    } else {
        *fg = att_pen[at] & 0x0f;
        *bg = att_pen[at] >> 4;
    }
}

/* ---- Prise en main ---- */

static void alert_text(char *out, int cap, const char *msg)
{
    /* "[3][ligne|ligne][ OK ]" : au plus 30 caracteres par ligne, coupees
     * aux espaces ; les fins de ligne du message console disparaissent. */
    int col = 0, lines = 1;
    const char *w;
    str_copy(out, "[3][", cap);
    while (*msg) {
        int l = 0;
        while (*msg == ' ' || *msg == '\r' || *msg == '\n') msg++;
        if (!*msg) break;
        w = msg;
        while (w[l] && w[l] != ' ' && w[l] != '\r' && w[l] != '\n') l++;
        if (col && col + 1 + l > 30) {
            if (++lines > 5) break;
            str_add(out, "|", cap);
            col = 0;
        } else if (col) {
            str_add(out, " ", cap);
            col++;
        }
        while (l-- > 0 && (int)strlen(out) < cap - 12) {
            char c[2];
            c[0] = (*msg == '[' || *msg == ']' || *msg == '|') ? ' ' : *msg;
            c[1] = 0;
            str_add(out, c, cap);
            msg++;
            col++;
        }
        while (*msg && *msg != ' ' && *msg != '\r' && *msg != '\n') msg++;
    }
    str_add(out, "][  OK  ]", cap);
}

void scr_fatal(const char *msg)
{
    char text[200];
    short own = gem_ap < 0;
    if (own) gem_ap = appl_init();
    if (gem_ap < 0) {
        /* Pas d'AES (lance depuis le dossier AUTO ?) : la console. */
        TRAP_WL(1, 0x09, msg);
        TRAP_W(1, 0x01);
        return;
    }
    alert_text(text, sizeof text, msg);
    graf_mouse(M_ARROW);
    form_alert(1, text);
    if (own) {
        appl_exit();
        gem_ap = -1;
    }
}

const char *scr_init(void)
{
    short work_out[57], wchar, hchar, wbox, hbox, bx, by, bw, bh, ww, wh, phys;

    gem_ap = appl_init();
    if (gem_ap < 0)
        return "TOSFCGEM.PRG is a GEM program: start it from the desktop, "
               "or run TOSFC.PRG.\r\n";
    phys = graf_handle(&wchar, &hchar, &wbox, &hbox);
    vdi_h = v_opnvwk(phys, work_out);
    if (vdi_h <= 0) {
        appl_exit();
        gem_ap = -1;
        return "TOS File Cmd: no VDI workstation.\r\n";
    }
    gem_scr_w = (short)(work_out[0] + 1);
    gem_scr_h = (short)(work_out[1] + 1);
    pens = work_out[13];
    if (gem_scr_w < 640) {
        v_clsvwk(vdi_h);
        appl_exit();
        gem_ap = -1;
        return "TOS File Cmd needs 80 columns: set the desktop to medium or high "
               "resolution (Options, Set Video), or run TOSFC.PRG.\r\n";
    }
    scr_mono = pens < 4;
    scr_cell_h = gem_scr_h >= 400 ? 16 : 8;
    scr_load_font();

    /* La plus grande fenetre qui tient sous la barre de menus. */
    wind_get(0, WF_WORKXYWH, &gem_dx, &gem_dy, &gem_dw, &gem_dh);
    wind_calc(WC_WORK, WKIND, gem_dx, gem_dy, gem_dw, gem_dh, &bx, &by, &ww, &wh);
    scr_rows = (short)(wh / scr_cell_h);
    if (scr_rows > SCR_ROWS) scr_rows = SCR_ROWS;
    if (scr_rows < 18) {
        v_clsvwk(vdi_h);
        appl_exit();
        gem_ap = -1;
        return "TOS File Cmd: the screen is too small for its window.\r\n";
    }
    if (ww > SCR_COLS * 8) ww = SCR_COLS * 8;
    wind_calc(WC_BORDER, WKIND, bx, by, ww, (short)(scr_rows * scr_cell_h), &bx, &by, &bw, &bh);
    gem_wh = wind_create(WKIND, bx, by, bw, bh);
    if (gem_wh < 0) {
        v_clsvwk(vdi_h);
        appl_exit();
        gem_ap = -1;
        return "TOS File Cmd: no window left. Close a window and try again.\r\n";
    }
    wind_set_str(gem_wh, WF_NAME, win_name);
    graf_mouse(M_ARROW);
    wind_open(gem_wh, bx, by, bw, bh);
    gem_window_moved();

    row_mfdb.fd_addr = rowbuf;
    row_mfdb.fd_w = SCR_COLS * 8;
    row_mfdb.fd_h = scr_cell_h;
    row_mfdb.fd_wdwidth = SCR_COLS / 2;
    row_mfdb.fd_stand = 0;
    row_mfdb.fd_nplanes = 1;
    screen_mfdb.fd_addr = 0;

    memset(scr_chr, ' ', sizeof scr_chr);
    memset(scr_att, A_NORMAL, sizeof scr_att);
    scr_invalidate();
    return 0;
}

void scr_exit(void)
{
    if (gem_wh >= 0) {
        wind_close(gem_wh);
        wind_delete(gem_wh);
        gem_wh = -1;
    }
    v_clsvwk(vdi_h);
    appl_exit();
    gem_ap = -1;
}

void gem_window_moved(void)
{
    wind_get(gem_wh, WF_WORKXYWH, &gem_wx, &gem_wy, &gem_ww, &gem_wh_px);
}

/* ---- Dessin ---- */

/* Les cellules x0..x1 de la ligne y, dans le rectangle (cx, cy, cw, ch) de
 * l'ecran. Le tampon de la ligne est deja rempli. */
static void blit_row(int y, int x0, int x1, short cx, short cy, short cw, short ch)
{
    const unsigned char *a = scr_att + y * SCR_COLS;
    short top = (short)(gem_wy + y * scr_cell_h), pxy[8], fg, bg;
    int x = x0;

    /* Les lignes de la grille au-dela de scr_rows n'existent pas. */
    if (top >= cy + ch || top + scr_cell_h <= cy) return;
    while (x <= x1) {
        int e = x, at = a[x];
        short l, r, t, b;
        short fg2, bg2;
        pens_of(at, &fg, &bg);
        /* Les attributs de memes couleurs ne font qu'une copie. */
        while (e < x1) {
            pens_of(a[e + 1], &fg2, &bg2);
            if (fg2 != fg || bg2 != bg) break;
            e++;
        }
        l = (short)(gem_wx + x * 8);
        r = (short)(gem_wx + e * 8 + 7);
        t = top;
        b = (short)(top + scr_cell_h - 1);
        if (l < cx) l = cx;
        if (r > cx + cw - 1) r = (short)(cx + cw - 1);
        if (t < cy) t = cy;
        if (b > cy + ch - 1) b = (short)(cy + ch - 1);
        if (l <= r && t <= b) {
            pxy[0] = (short)(l - gem_wx);
            pxy[1] = (short)(t - top);
            pxy[2] = (short)(r - gem_wx);
            pxy[3] = (short)(b - top);
            pxy[4] = l;
            pxy[5] = t;
            pxy[6] = r;
            pxy[7] = b;
            vrt_cpyfm(vdi_h, MD_REPLACE, pxy, &row_mfdb, &screen_mfdb, fg, bg);
        }
        x = e + 1;
    }
}

static void fill_row(int y, int x0, int x1)
{
    const unsigned char *c = scr_chr + y * SCR_COLS;
    int x, r;
    for (x = x0; x <= x1; x++) {
        const unsigned char *g = scr_font + ((unsigned)c[x] << 4);
        unsigned char *p = rowbuf + x;
        for (r = 0; r < scr_cell_h; r++) p[r * SCR_COLS] = g[r];
    }
}

/* Intersection de deux rectangles dans le premier ; 0 si vide. */
static int clip(short *x, short *y, short *w, short *h, short x2, short y2, short w2, short h2)
{
    short l = *x > x2 ? *x : x2, t = *y > y2 ? *y : y2;
    short r = (*x + *w < x2 + w2) ? *x + *w : x2 + w2;
    short b = (*y + *h < y2 + h2) ? *y + *h : y2 + h2;
    if (r <= l || b <= t) return 0;
    *x = l; *y = t; *w = (short)(r - l); *h = (short)(b - t);
    return 1;
}

/* Spans a dessiner, ligne par ligne (-1 : rien). */
static signed char span0[SCR_ROWS], span1[SCR_ROWS];

static void draw_spans(short ax, short ay, short aw, short ah)
{
    short rx, ry, rw, rh;
    int y;
    if (gem_wh < 0 || gfx) return;
    if (!clip(&ax, &ay, &aw, &ah, gem_wx, gem_wy, gem_ww, gem_wh_px)) return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF);
    for (y = 0; y < scr_rows; y++) {
        if (span0[y] < 0) continue;
        fill_row(y, span0[y], span1[y]);
        wind_get(gem_wh, WF_FIRSTXYWH, &rx, &ry, &rw, &rh);
        while (rw && rh) {
            if (clip(&rx, &ry, &rw, &rh, ax, ay, aw, ah) &&
                clip(&rx, &ry, &rw, &rh, 0, 0, gem_scr_w, gem_scr_h))
                blit_row(y, span0[y], span1[y], rx, ry, rw, rh);
            wind_get(gem_wh, WF_NEXTXYWH, &rx, &ry, &rw, &rh);
        }
    }
    graf_mouse(M_ON);
    wind_update(END_UPDATE);
}

void gem_redraw(short x, short y, short w, short h)
{
    int r;
    for (r = 0; r < SCR_ROWS; r++) {
        span0[r] = 0;
        span1[r] = SCR_COLS - 1;
    }
    draw_spans(x, y, w, h);
}

void scr_flush(void)
{
    int x, y, any = 0;
    if (gfx || gem_wh < 0) return;
    for (y = 0; y < SCR_ROWS; y++) {
        const unsigned char *c = scr_chr + y * SCR_COLS, *a = scr_att + y * SCR_COLS;
        unsigned char *dc = scr_drawn_chr + y * SCR_COLS, *da = scr_drawn_att + y * SCR_COLS;
        span0[y] = -1;
        if (!scr_row_dirty[y] || y >= scr_rows) {
            scr_row_dirty[y] = 0;
            continue;
        }
        scr_row_dirty[y] = 0;
        for (x = 0; x < SCR_COLS; x++)
            if (c[x] != dc[x] || a[x] != da[x]) {
                if (span0[y] < 0) span0[y] = (signed char)x;
                span1[y] = (signed char)x;
                dc[x] = c[x];
                da[x] = a[x];
            }
        if (span0[y] >= 0) any = 1;
    }
    if (any) draw_spans(gem_wx, gem_wy, gem_ww, gem_wh_px);
}

/* Le pointeur est celui du GEM. */
void scr_pointer(int x, int y)
{
    (void)x;
    (void)y;
}

/* ---- Visionneuses ---- */

unsigned char *scr_graphics(int rez, const unsigned short *pal)
{
    int i;
    if (!gfx) {
        /* Tout l'ecran pour l'image : plus personne ne dessine. */
        wind_update(BEG_UPDATE);
        graf_mouse(M_OFF);
        gfx_rez = Getrez();
        for (i = 0; i < 16; i++) gfx_pal[i] = Setcolor(i, -1);
        gfx = 1;
    }
    if (!scr_mono) {
        static const short black[16];
        Setpalette(black);
        Vsync();
        Setscreen(-1L, -1L, rez);
        if (pal) Setpalette(pal);
    }
    return Logbase();
}

void scr_text(void)
{
    if (gfx) {
        if (!scr_mono) {
            static const short black[16];
            Setpalette(black);
            Vsync();
            Setscreen(-1L, -1L, gfx_rez);
            Setpalette(gfx_pal);
            Vsync();
        }
        gfx = 0;
        graf_mouse(M_ON);
        wind_update(END_UPDATE);
        /* Le bureau, les icones et chaque fenetre : l'AES envoie a chacun
         * ses messages de redessin. */
        form_dial(FMD_FINISH, 0, 0, gem_scr_w, gem_scr_h);
    }
    scr_invalidate();
}
