/*
 * screen_st.c -- l'ecran texte de TOSFC, dessine en memoire video.
 *
 * Moyenne resolution (640 x 200, 4 couleurs) : police systeme 8 x 8.
 * Haute resolution (640 x 400, monochrome) : police systeme 8 x 16.
 * En basse resolution, on passe en moyenne le temps du programme et on remet
 * tout (resolution, palette) en partant. La grille et la police : screen.c.
 */
#include "screen.h"
#include "scrint.h"
#include "tos.h"
#include "libc.h"

static unsigned char *vram;
static short old_rez = -1;
static short old_pal[16];
static short pal_saved;
static short ptr_x = -1, ptr_y = -1;
static short drawn_ptr_x = -1, drawn_ptr_y = -1;
static void *linea_vars;

/* Couleurs de fond (bits hauts) et de texte (bits bas) par attribut.
 * Palette : 0 bleu, 1 cyan, 2 jaune, 3 blanc. */
static const unsigned char att_color[A_COUNT] = {
    0x01,   /* A_NORMAL : cyan sur bleu */
    0x01,   /* A_FRAME */
    0x02,   /* A_TAG : jaune sur bleu */
    0x10,   /* A_CURSOR : bleu sur cyan */
    0x12,   /* A_CURTAG : jaune sur cyan */
    0x30,   /* A_DIALOG : bleu sur blanc */
    0x13,   /* A_DLGSEL : blanc sur cyan */
    0x03,   /* A_BARKEY : blanc sur bleu */
    0x10,   /* A_BARTXT : bleu sur cyan */
    0x03,   /* A_TITLE : blanc sur bleu */
};
/* Monochrome : 1 = inverse video. */
static const unsigned char att_mono_rev[A_COUNT] = {
    0, 0, 0, 1, 1, 0, 1, 0, 1, 0
};
static const short palette[4] = { 0x004, 0x066, 0x760, 0x777 };

static void make_masks(void);

static void linea_hide_mouse(void)
{
    __asm__ volatile (".dc.w 0xa00a" : : : "d0", "d1", "d2", "a0", "a1", "a2",
                      "memory", "cc");
}

static void linea_show_mouse(void)
{
    /* $A009 lit INTIN[0] : 1 retire notre masquage sans forcer l'affichage.
     * Depuis le dossier AUTO, le VDI n'est pas encore ouvert et le pointeur
     * INTIN de la Line-A est nul : on lui prete notre propre tableau. */
    short **intin = (short **)((char *)linea_vars + 8);
    short *old = *intin;
    static short mine[2];
    mine[0] = 1;
    *intin = mine;
    __asm__ volatile (".dc.w 0xa009" : : : "d0", "d1", "d2", "a0", "a1", "a2",
                      "memory", "cc");
    *intin = old;
}

/* ---- Prise en main de l'ecran ---- */

const char *scr_init(void)
{
    short rez = Getrez(), i;

    if (rez == 2) {
        scr_mono = 1;
        scr_cell_h = 16;
    } else if (rez == 0 || rez == 1) {
        scr_mono = 0;
        scr_cell_h = 8;
    } else {
        return "TOS File Cmd needs ST low, medium or high resolution.\r\n";
    }
    linea_vars = scr_load_font();
    linea_hide_mouse();
    Cursconf(0, 0);

    if (!scr_mono) {
        for (i = 0; i < 16; i++) old_pal[i] = Setcolor(i, -1);
        pal_saved = 1;
        if (rez == 0) {
            old_rez = 0;
            Setscreen(-1L, -1L, 1);
        }
        for (i = 0; i < 4; i++) (void)Setcolor(i, palette[i]);
    }
    vram = Logbase();
    make_masks();
    memset(scr_chr, ' ', sizeof scr_chr);
    memset(scr_att, A_NORMAL, sizeof scr_att);
    scr_invalidate();
    return 0;
}

void scr_exit(void)
{
    /* Ecran efface en couleur 0 : le bureau ou le dossier AUTO repartent
     * d'une page propre. */
    long i, n = 32000 / 4;
    unsigned long *p = (unsigned long *)vram;
    for (i = 0; i < n; i++) p[i] = 0;
    if (old_rez >= 0) Setscreen(-1L, -1L, old_rez);
    if (pal_saved) {
        Setpalette(old_pal);
        Vsync();
    }
    linea_show_mouse();
}

void scr_fatal(const char *msg)
{
    TRAP_WL(1, 0x09, msg);              /* Cconws */
    TRAP_W(1, 0x01);                    /* Cconin */
}

/* ---- Visionneuses ---- */

unsigned char *scr_graphics(int rez, const unsigned short *pal)
{
    if (!scr_mono) {
        /* Ecran noir pendant le changement : ni l'ancien texte dans les
         * nouvelles couleurs, ni l'image dans les anciennes. */
        static const short black[16];
        Setpalette(black);
        Vsync();
        Setscreen(-1L, -1L, rez);
        if (pal) Setpalette(pal);
    }
    return vram;
}

void scr_text(void)
{
    int i;
    if (!scr_mono) {
        Setscreen(-1L, -1L, 1);
        for (i = 0; i < 4; i++) (void)Setcolor(i, palette[i]);
        Vsync();
    }
    scr_invalidate();
}

/* ---- Pointeur ---- */

void scr_pointer(int x, int y)
{
    ptr_x = (short)x;
    ptr_y = (short)y;
}

/*
 * Une cellule. Pour chaque plan, octet = (glyphe & a) ^ b :
 *   texte 1, fond 0 : a = $FF, b = 0     (le glyphe)
 *   texte 0, fond 1 : a = $FF, b = $FF   (le glyphe inverse)
 *   texte 1, fond 1 : a = 0,   b = $FF   (plein)
 *   texte 0, fond 0 : a = 0,   b = 0     (vide)
 * Les masques sont calcules une fois par attribut (et par inversion sous le
 * pointeur), les lignes de pixels sont deroulees : un ecran complet se
 * redessine en quelques trames a 8 MHz.
 */
static unsigned char masks[2][A_COUNT][4];
static unsigned long row_addr[SCR_ROWS];

static void make_masks(void)
{
    int inv, at, y;
    for (inv = 0; inv < 2; inv++)
        for (at = 0; at < A_COUNT; at++) {
            unsigned char col = att_color[at];
            int fg = col & 0x0f, bg = col >> 4;
            unsigned char *m = masks[inv][at];
            if (inv) { int t = fg; fg = bg; bg = t; }
            if (scr_mono) {
                m[0] = (att_mono_rev[at] ^ inv) ? 0xff : 0;
                continue;
            }
            m[0] = ((fg ^ bg) & 1) ? 0xff : 0;
            m[1] = (bg & 1) ? 0xff : 0;
            m[2] = ((fg ^ bg) & 2) ? 0xff : 0;
            m[3] = (bg & 2) ? 0xff : 0;
        }
    for (y = 0; y < SCR_ROWS; y++)
        row_addr[y] = (unsigned long)vram + (unsigned long)y * (scr_mono ? 16 * 80 : 8 * 160);
}

static void draw_cell(int x, int y, unsigned char ch, unsigned char at)
{
    const unsigned char *g = scr_font + ((unsigned)ch << 4);
    const unsigned char *m = masks[at >> 7][at & 0x7f];

    if (scr_mono) {
        unsigned char *p = (unsigned char *)row_addr[y] + x;
        unsigned char i = m[0];
        p[0] = g[0] ^ i;     p[80] = g[1] ^ i;    p[160] = g[2] ^ i;   p[240] = g[3] ^ i;
        p[320] = g[4] ^ i;   p[400] = g[5] ^ i;   p[480] = g[6] ^ i;   p[560] = g[7] ^ i;
        p[640] = g[8] ^ i;   p[720] = g[9] ^ i;   p[800] = g[10] ^ i;  p[880] = g[11] ^ i;
        p[960] = g[12] ^ i;  p[1040] = g[13] ^ i; p[1120] = g[14] ^ i; p[1200] = g[15] ^ i;
    } else {
        unsigned char *p = (unsigned char *)row_addr[y] + ((x >> 1) << 2) + (x & 1);
        unsigned char a0 = m[0], b0 = m[1], a1 = m[2], b1 = m[3];
#define ROW(r) p[(r) * 160] = (g[r] & a0) ^ b0; p[(r) * 160 + 2] = (g[r] & a1) ^ b1
        ROW(0); ROW(1); ROW(2); ROW(3); ROW(4); ROW(5); ROW(6); ROW(7);
#undef ROW
    }
}

void scr_flush(void)
{
    int x, y;
    if (ptr_x != drawn_ptr_x || ptr_y != drawn_ptr_y) {
        if (drawn_ptr_y >= 0) scr_row_dirty[drawn_ptr_y] = 1;
        if (ptr_y >= 0) scr_row_dirty[ptr_y] = 1;
        drawn_ptr_x = ptr_x;
        drawn_ptr_y = ptr_y;
    }
    for (y = 0; y < SCR_ROWS; y++) {
        const unsigned char *c, *a;
        unsigned char *dc, *da;
        if (!scr_row_dirty[y]) continue;
        scr_row_dirty[y] = 0;
        c = scr_chr + y * SCR_COLS;
        a = scr_att + y * SCR_COLS;
        dc = scr_drawn_chr + y * SCR_COLS;
        da = scr_drawn_att + y * SCR_COLS;
        /* Quatre cellules a la fois ; la cellule du pointeur porte le bit 7
         * dans scr_drawn_att, elle est donc toujours revue. */
        for (x = 0; x < SCR_COLS; x += 4) {
            int k;
            if (*(const unsigned long *)(c + x) == *(const unsigned long *)(dc + x) &&
                *(const unsigned long *)(a + x) == *(const unsigned long *)(da + x) &&
                (y != ptr_y || ptr_x < x || ptr_x >= x + 4))
                continue;
            for (k = x; k < x + 4; k++) {
                unsigned char at = a[k];
                if (y == ptr_y && k == ptr_x) at |= 0x80;
                if (dc[k] != c[k] || da[k] != at) {
                    draw_cell(k, y, c[k], at);
                    dc[k] = c[k];
                    da[k] = at;
                }
            }
        }
    }
}
