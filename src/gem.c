/*
 * gem.c -- AES et VDI par le trap #2 : d0 = 200 (AES) ou 115 (VDI), d1 =
 * l'adresse du bloc de parametres. Les tableaux sont statiques : TOSFC
 * n'appelle jamais le GEM depuis une interruption ni depuis un gestionnaire
 * critique (ui.c ne l'installe pas dans cette version).
 */
#include "gem.h"

static short control[5];
static short global[15];
static short a_in[16];
static short a_out[8];
static const void *a_adr[4];
static void *a_adr_out[2];
static void *aespb[6] = { control, global, a_in, a_out, a_adr, a_adr_out };

static short contrl[12];
static short intin[16];
static short ptsin[8];
static short intout[64];
static short ptsout[16];
static void *vdipb[5] = { contrl, intin, ptsin, intout, ptsout };

#define GEM_CLOBBERS "d0", "d1", "d2", "a0", "a1", "a2", "memory", "cc"

static short aes(short op, short nin, short nout, short nadr)
{
    control[0] = op;
    control[1] = nin;
    control[2] = nout;
    control[3] = nadr;
    control[4] = 0;
    __asm__ volatile ("move.l %0,%%d1\n\tmove.w #200,%%d0\n\ttrap #2"
                      : : "r"(aespb) : GEM_CLOBBERS);
    return a_out[0];
}

static void vdi(short op, short npts, short nint, short handle)
{
    contrl[0] = op;
    contrl[1] = npts;
    contrl[3] = nint;
    contrl[6] = handle;
    __asm__ volatile ("move.l %0,%%d1\n\tmoveq #115,%%d0\n\ttrap #2"
                      : : "r"(vdipb) : GEM_CLOBBERS);
}

short appl_init(void)
{
    /* global[0] (version de l'AES) reste nul si l'AES n'est pas la. */
    global[0] = 0;
    a_out[0] = -1;
    aes(10, 0, 1, 0);
    return global[0] ? a_out[0] : -1;
}

short appl_exit(void) { return aes(19, 0, 1, 0); }

void evnt_multi(short flags, long timer, GEMEV *ev)
{
    a_in[0] = flags;
    /* Bouton : 0x100 inverse la condition. Masque 3, etat 0 : on revient des
     * qu'un des deux boutons n'est plus relache, le droit compris. */
    a_in[1] = 0x101;
    a_in[2] = 3;
    a_in[3] = 0;
    a_in[4] = a_in[5] = a_in[6] = a_in[7] = a_in[8] = 0;
    a_in[9] = a_in[10] = a_in[11] = a_in[12] = a_in[13] = 0;
    a_in[14] = (short)(timer & 0xffff);
    a_in[15] = (short)(timer >> 16);
    a_adr[0] = ev->msg;
    aes(25, 16, 7, 1);
    ev->which = a_out[0];
    ev->mx = a_out[1];
    ev->my = a_out[2];
    ev->button = a_out[3];
    ev->kstate = a_out[4];
    ev->key = a_out[5];
    ev->clicks = a_out[6];
}

void evnt_release(void)
{
    a_in[0] = 1;
    a_in[1] = 3;
    a_in[2] = 0;
    aes(21, 3, 5, 0);
}

short menu_bar(OBJECT *tree, short show)
{
    a_in[0] = show;
    a_adr[0] = tree;
    return aes(30, 1, 1, 1);
}

short menu_tnormal(OBJECT *tree, short title, short normal)
{
    a_in[0] = title;
    a_in[1] = normal;
    a_adr[0] = tree;
    return aes(33, 2, 1, 1);
}

short form_alert(short def, const char *text)
{
    a_in[0] = def;
    a_adr[0] = text;
    return aes(52, 1, 1, 1);
}

short form_dial(short mode, short x, short y, short w, short h)
{
    a_in[0] = mode;
    a_in[1] = x; a_in[2] = y; a_in[3] = w; a_in[4] = h;
    a_in[5] = x; a_in[6] = y; a_in[7] = w; a_in[8] = h;
    return aes(51, 9, 1, 0);
}

short graf_handle(short *wchar, short *hchar, short *wbox, short *hbox)
{
    aes(77, 0, 5, 0);
    *wchar = a_out[1];
    *hchar = a_out[2];
    *wbox = a_out[3];
    *hbox = a_out[4];
    return a_out[0];
}

short graf_mouse(short mode)
{
    a_in[0] = mode;
    a_adr[0] = 0;
    return aes(78, 1, 1, 1);
}

short wind_create(short kind, short x, short y, short w, short h)
{
    a_in[0] = kind;
    a_in[1] = x; a_in[2] = y; a_in[3] = w; a_in[4] = h;
    return aes(100, 5, 1, 0);
}

short wind_open(short h, short x, short y, short w, short hh)
{
    a_in[0] = h;
    a_in[1] = x; a_in[2] = y; a_in[3] = w; a_in[4] = hh;
    return aes(101, 5, 1, 0);
}

short wind_close(short h)
{
    a_in[0] = h;
    return aes(102, 1, 1, 0);
}

short wind_delete(short h)
{
    a_in[0] = h;
    return aes(103, 1, 1, 0);
}

short wind_get(short h, short field, short *x, short *y, short *w, short *hh)
{
    a_in[0] = h;
    a_in[1] = field;
    aes(104, 2, 5, 0);
    *x = a_out[1];
    *y = a_out[2];
    *w = a_out[3];
    *hh = a_out[4];
    return a_out[0];
}

short wind_set(short h, short field, short a, short b, short c, short d)
{
    a_in[0] = h;
    a_in[1] = field;
    a_in[2] = a; a_in[3] = b; a_in[4] = c; a_in[5] = d;
    return aes(105, 6, 1, 0);
}

short wind_set_str(short h, short field, const char *s)
{
    unsigned long p = (unsigned long)s;
    return wind_set(h, field, (short)(p >> 16), (short)(p & 0xffff), 0, 0);
}

short wind_update(short mode)
{
    a_in[0] = mode;
    return aes(107, 1, 1, 0);
}

short wind_calc(short type, short kind, short x, short y, short w, short h,
                short *ox, short *oy, short *ow, short *oh)
{
    a_in[0] = type;
    a_in[1] = kind;
    a_in[2] = x; a_in[3] = y; a_in[4] = w; a_in[5] = h;
    aes(108, 6, 5, 0);
    *ox = a_out[1];
    *oy = a_out[2];
    *ow = a_out[3];
    *oh = a_out[4];
    return a_out[0];
}

short rsrc_obfix(OBJECT *tree, short obj)
{
    a_in[0] = obj;
    a_adr[0] = tree;
    return aes(114, 1, 1, 1);
}

short v_opnvwk(short phys, short *work_out)
{
    int i;
    for (i = 0; i < 10; i++) intin[i] = 1;
    intin[10] = 2;                      /* coordonnees en points ecran */
    /* La station ecrit 45 mots dans intout et 6 points dans ptsout. */
    vdi(100, 0, 11, phys);
    for (i = 0; i < 45; i++) work_out[i] = intout[i];
    for (i = 0; i < 12; i++) work_out[45 + i] = ptsout[i];
    return contrl[6];
}

void v_clsvwk(short handle)
{
    vdi(101, 0, 0, handle);
}

void vrt_cpyfm(short handle, short mode, const short *pxy, MFDB *src, MFDB *dst,
               short fg, short bg)
{
    int i;
    intin[0] = mode;
    intin[1] = fg;
    intin[2] = bg;
    for (i = 0; i < 8; i++) ptsin[i] = pxy[i];
    /* Les adresses des MFDB, en deux mots chacune (contrl[7..10]). */
    contrl[7] = (short)((unsigned long)src >> 16);
    contrl[8] = (short)((unsigned long)src & 0xffff);
    contrl[9] = (short)((unsigned long)dst >> 16);
    contrl[10] = (short)((unsigned long)dst & 0xffff);
    vdi(121, 4, 3, handle);
}
