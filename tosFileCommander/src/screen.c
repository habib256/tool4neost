/*
 * screen.c -- la grille de texte de TOSFC, commune aux deux versions.
 *
 * Les cellules (scr_chr/scr_att), la police de la ROM et les glyphes des
 * cadres. Le dessin est ailleurs : screen_st.c ecrit dans la memoire video
 * (programme TOS plein ecran), screen_gem.c passe par le VDI dans une
 * fenetre GEM. Les polices viennent de la Line-A : ce sont celles de la
 * ROM, a l'identique sur tous les TOS et EmuTOS.
 */
#include "screen.h"
#include "scrint.h"
#include "libc.h"

unsigned char scr_chr[SCR_ROWS * SCR_COLS] __attribute__((aligned(4)));
unsigned char scr_att[SCR_ROWS * SCR_COLS] __attribute__((aligned(4)));
short scr_mono;
short scr_cell_h;
short scr_rows = SCR_ROWS;

unsigned char scr_drawn_chr[SCR_ROWS * SCR_COLS] __attribute__((aligned(4)));
unsigned char scr_drawn_att[SCR_ROWS * SCR_COLS] __attribute__((aligned(4)));
unsigned char scr_font[256 * 16];
/* Lignes a comparer au prochain scr_flush : une trame sans changement ne
 * coute presque rien, au lieu de 2000 comparaisons. */
unsigned char scr_row_dirty[SCR_ROWS];

static void make_glyphs(void);

/* ---- Line-A ---- */

void *scr_load_font(void)
{
    register void *a0 __asm__("a0");
    register void *a1 __asm__("a1");
    void **fonts, *vars;
    const unsigned char *hdr;
    const unsigned short *off;
    const unsigned char *dat;
    short first, last, fw, fh, c, r;

    __asm__ volatile (".dc.w 0xa000" : "=r"(a0), "=r"(a1)
                      : : "d0", "d1", "d2", "a2", "memory", "cc");
    /* a0 n'est sur qu'a la sortie de l'asm : un appel l'ecraserait. */
    vars = a0;
    fonts = (void **)a1;
    hdr = fonts[scr_cell_h == 16 ? 2 : 1];

    first = *(const short *)(hdr + 36);
    last = *(const short *)(hdr + 38);
    off = *(const unsigned short **)(hdr + 72);
    dat = *(const unsigned char **)(hdr + 76);
    fw = *(const short *)(hdr + 80);
    fh = *(const short *)(hdr + 82);
    if (fh > scr_cell_h) fh = scr_cell_h;
    memset(scr_font, 0, sizeof scr_font);
    for (c = first; c <= last && c < 256; c++) {
        const unsigned char *g = dat + (off[c - first] >> 3);
        for (r = 0; r < fh; r++)
            scr_font[c * 16 + r] = g[r * fw];
    }
    make_glyphs();
    return vars;
}

/* ---- Glyphes des cadres ---- */

static void glyph_set(int c, int row, unsigned char bits)
{
    scr_font[c * 16 + row] |= bits;
}

/* Trace une ligne horizontale de la colonne x0 a x1 (0..7). */
static void hline(int c, int row, int x0, int x1)
{
    int x;
    for (x = x0; x <= x1; x++) glyph_set(c, row, (unsigned char)(0x80 >> x));
}

static void vline(int c, int col, int y0, int y1)
{
    int y;
    for (y = y0; y <= y1; y++) glyph_set(c, y, (unsigned char)(0x80 >> col));
}

static void make_glyphs(void)
{
    int H = scr_cell_h, e = H - 1;
    /* Lignes doubles : rangees r1/r2 et colonnes c1/c2 ; simple au milieu. */
    int r1 = H / 2 - 2, r2 = H / 2, rs = H / 2 - 1;
    int c1 = 2, c2 = 4, cs = 3;
    int c, r;
    static const unsigned char check[8] = {
        0x00, 0x01, 0x03, 0x06, 0xcc, 0x78, 0x30, 0x00 };
    static const unsigned char updir[8] = {
        0x10, 0x38, 0x7c, 0xfe, 0x38, 0x38, 0x38, 0x00 };
    static const unsigned char note[8] = {
        0x0c, 0x0e, 0x0b, 0x09, 0x08, 0x78, 0xf8, 0x70 };

    for (c = 0x0e; c <= 0x1f; c++) memset(scr_font + c * 16, 0, 16);

    hline(G_DH, r1, 0, 7); hline(G_DH, r2, 0, 7);
    vline(G_DV, c1, 0, e); vline(G_DV, c2, 0, e);

    hline(G_DTL, r1, c1, 7); vline(G_DTL, c1, r1, e);
    hline(G_DTL, r2, c2, 7); vline(G_DTL, c2, r2, e);

    hline(G_DTR, r1, 0, c2); vline(G_DTR, c2, r1, e);
    hline(G_DTR, r2, 0, c1); vline(G_DTR, c1, r2, e);

    hline(G_DBL, r2, c1, 7); vline(G_DBL, c1, 0, r2);
    hline(G_DBL, r1, c2, 7); vline(G_DBL, c2, 0, r1);

    hline(G_DBR, r2, 0, c2); vline(G_DBR, c2, 0, r2);
    hline(G_DBR, r1, 0, c1); vline(G_DBR, c1, 0, r1);

    hline(G_DTS, r1, 0, 7); hline(G_DTS, r2, 0, 7); vline(G_DTS, cs, r2, e);
    hline(G_DBS, r1, 0, 7); hline(G_DBS, r2, 0, 7); vline(G_DBS, cs, 0, r1);
    vline(G_DLS, c1, 0, e); vline(G_DLS, c2, 0, e); hline(G_DLS, rs, c2, 7);
    vline(G_DRS, c1, 0, e); vline(G_DRS, c2, 0, e); hline(G_DRS, rs, 0, c1);

    vline(G_SV, cs, 0, e);
    hline(G_SH, rs, 0, 7);
    hline(G_SBT, rs, 0, 7); vline(G_SBT, cs, 0, rs);

    for (r = 0; r < H; r++) {
        int s = r * 8 / H;
        scr_font[G_CHECK * 16 + r] = check[s];
        scr_font[G_UPDIR * 16 + r] = updir[s];
        scr_font[G_NOTE * 16 + r] = note[s];
        scr_font[G_SHADE * 16 + r] = (r & 1) ? 0x55 : 0xaa;
        scr_font[G_BLOCK * 16 + r] = 0xff;
    }
}

/* ---- Cellules ---- */

void scr_puts(int x, int y, const char *s, int attr)
{
    unsigned char *c, *a;
    if ((unsigned)y >= SCR_ROWS || x < 0) return;
    c = scr_chr + y * SCR_COLS + x;
    a = scr_att + y * SCR_COLS + x;
    while (*s && x++ < SCR_COLS) {
        *c++ = (unsigned char)*s++;
        *a++ = (unsigned char)attr;
    }
    scr_row_dirty[y] = 1;
}

void scr_field(int x, int y, int w, const char *s, int attr)
{
    unsigned char *c, *a;
    if ((unsigned)y >= SCR_ROWS || x < 0) return;
    if (x + w > SCR_COLS) w = SCR_COLS - x;
    c = scr_chr + y * SCR_COLS + x;
    a = scr_att + y * SCR_COLS + x;
    while (w-- > 0) {
        *c++ = *s ? (unsigned char)*s++ : ' ';
        *a++ = (unsigned char)attr;
    }
    scr_row_dirty[y] = 1;
}

void scr_fill(int x, int y, int w, int ch, int attr)
{
    if ((unsigned)y >= SCR_ROWS || x < 0) return;
    if (x + w > SCR_COLS) w = SCR_COLS - x;
    if (w <= 0) return;
    memset(scr_chr + y * SCR_COLS + x, ch, w);
    memset(scr_att + y * SCR_COLS + x, attr, w);
    scr_row_dirty[y] = 1;
}

void scr_attr(int x, int y, int w, int attr)
{
    int i;
    if (y < 0 || y >= SCR_ROWS) return;
    for (i = 0; i < w; i++)
        if (x + i >= 0 && x + i < SCR_COLS)
            scr_att[y * SCR_COLS + x + i] = (unsigned char)attr;
    scr_row_dirty[y] = 1;
}

void scr_box(int x, int y, int w, int h, int attr)
{
    int i;
    scr_putc(x, y, G_DTL, attr);
    scr_fill(x + 1, y, w - 2, G_DH, attr);
    scr_putc(x + w - 1, y, G_DTR, attr);
    for (i = 1; i < h - 1; i++) {
        scr_putc(x, y + i, G_DV, attr);
        scr_fill(x + 1, y + i, w - 2, ' ', attr);
        scr_putc(x + w - 1, y + i, G_DV, attr);
    }
    scr_putc(x, y + h - 1, G_DBL, attr);
    scr_fill(x + 1, y + h - 1, w - 2, G_DH, attr);
    scr_putc(x + w - 1, y + h - 1, G_DBR, attr);
}

void scr_touch(void)
{
    memset(scr_row_dirty, 1, sizeof scr_row_dirty);
}

void scr_invalidate(void)
{
    memset(scr_drawn_att, 0xff, sizeof scr_drawn_att);
    scr_touch();
}

