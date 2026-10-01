/*
 * input_gem.c -- clavier, souris et menus de la version GEM, par l'AES.
 *
 * Les evenements du coeur (EVENT) sont tires d'evnt_multi : touches telles
 * que le BIOS les donne, clic gauche ou droit dans la fenetre converti en
 * cellule. Les messages de l'AES (redessin, deplacement, fenetre passee
 * devant) sont traites ici, sans remonter. Un choix de menu ou la case de
 * fermeture arrivent comme la touche de leur raccourci, et seulement quand
 * le programme attend une commande (in_menu) : jamais dans une boite de
 * dialogue, ou une lettre de menu pourrait choisir un bouton.
 *
 * Hors de l'attente d'une commande, l'application garde la main sur la
 * souris (BEG_MCTRL) : la barre de menus ne s'ouvre pas, aucun accessoire
 * ne demarre au milieu d'une question posee pendant une operation.
 *
 * ESC pendant une operation longue se lit au BIOS comme dans la version TOS :
 * sans passer par l'AES, aucun accessoire ne tourne pendant une copie.
 */
#include "input.h"
#include "screen.h"
#include "gem.h"
#include "gemwin.h"
#include "tos.h"
#include "libc.h"

unsigned long in_idle_polls;

static short menu_on;
static short mctrl;                     /* BEG_MCTRL tenu */

/* ---- La barre de menus, construite ici (pas de fichier .RSC) ---- */

typedef struct {
    const char *text;
    short scan, ascii;                  /* raccourci envoye ; 0, 0 = trait */
} ITEM;

#define SEP { "------------------------", 0, 0 }

static const ITEM desk_items[] = {
    { "  About TOS File Cmd... ", SC_HELP, 0 },
    { "------------------------", 0, 0 },
    { "1", 0, 0 }, { "2", 0, 0 }, { "3", 0, 0 },
    { "4", 0, 0 }, { "5", 0, 0 }, { "6", 0, 0 },
};
static const ITEM file_items[] = {
    { "  Open           Return ", SC_RETURN, 13 },
    { "  View as text        T ", 0, 'T' },
    { "  Show picture        I ", 0, 'I' },
    { "  Hex dump            H ", 0, 'H' },
    { "  Edit                E ", 0, 'E' },
    SEP,
    { "  Copy                C ", 0, 'C' },
    { "  Move                V ", 0, 'V' },
    { "  Rename              R ", 0, 'R' },
    { "  Delete              D ", 0, 'D' },
    { "  New folder          K ", 0, 'K' },
    { "  Attributes          A ", 0, 'A' },
    SEP,
    { "  Quit                Q ", 0, 'Q' },
};
static const ITEM panel_items[] = {
    { "  Switch panel      Tab ", SC_TAB, 9 },
    { "  Parent folder     Esc ", SC_ESC, 27 },
    { "  Drives              L ", 0, 'L' },
    { "  Sort order          S ", 0, 'S' },
    { "  Read again     Ctrl R ", 0, 0x12 },
    SEP,
    { "  Tag all             + ", 0, '+' },
    { "  Untag all           - ", 0, '-' },
    { "  Invert tags         * ", 0, '*' },
};
static const ITEM tools_items[] = {
    { "  Floppy tools...     F ", 0, 'F' },
    { "  Music box...        M ", 0, 'M' },
    { "  Pause music         P ", 0, 'P' },
    SEP,
    { "  Options...          O ", 0, 'O' },
    { "  Keys and help       ? ", SC_HELP, 0 },
};

typedef struct {
    const char *title;
    const ITEM *items;
    short n;
} MENU;

#define N(a) (short)(sizeof a / sizeof a[0])
static const MENU menus[] = {
    { " TOSFC ", desk_items, N(desk_items) },
    { " File ", file_items, N(file_items) },
    { " Panel ", panel_items, N(panel_items) },
    { " Tools ", tools_items, N(tools_items) },
};
#define NMENUS N(menus)
#define NOBJ 64                 /* build_menu en pose 49 */

static OBJECT tree[NOBJ];
static const ITEM *item_of[NOBJ];

/* Coordonnees de ressource : octet bas en caracteres, octet haut en points. */
#define CH(c, px) (short)(((px) << 8) | (c))

static void obj(int i, int type, const void *spec, int x, int y, int w, int h)
{
    tree[i].ob_next = tree[i].ob_head = tree[i].ob_tail = -1;
    tree[i].ob_type = (unsigned short)type;
    tree[i].ob_flags = 0;
    tree[i].ob_state = 0;
    tree[i].ob_spec = spec;
    tree[i].ob_x = (short)x;
    tree[i].ob_y = (short)y;
    tree[i].ob_width = (short)w;
    tree[i].ob_height = (short)h;
}

/* Ajoute child a la fin des enfants de parent. */
static void adopt(int parent, int child)
{
    if (tree[parent].ob_head < 0) tree[parent].ob_head = (short)child;
    else tree[tree[parent].ob_tail].ob_next = (short)child;
    tree[parent].ob_tail = (short)child;
    tree[child].ob_next = (short)parent;
}

static void build_menu(void)
{
    int i, m, k, n = 0, tx = 0, screen;
    /* 0 racine, 1 barre, 2 zone des titres, puis les titres. */
    obj(n++, G_IBOX, 0, 0, 0, SCR_COLS, SCR_ROWS);
    obj(n++, G_BOX, (const void *)0x00001100L, 0, 0, SCR_COLS, CH(1, 2));
    obj(n++, G_IBOX, 0, 2, 0, 0, CH(1, 3));
    adopt(0, 1);
    adopt(1, 2);
    for (m = 0; m < NMENUS; m++) {
        int w = (int)strlen(menus[m].title);
        obj(n, G_TITLE, menus[m].title, tx, 0, w, CH(1, 3));
        adopt(2, n++);
        tx += w;
    }
    tree[2].ob_width = (short)tx;
    screen = n;
    obj(n++, G_IBOX, 0, 0, CH(1, 3), SCR_COLS, 19);
    adopt(0, screen);
    tx = 0;
    for (m = 0; m < NMENUS; m++) {
        int box = n, w = (int)strlen(menus[m].items[0].text);
        obj(n++, G_BOX, (const void *)0x00FF1100L, 2 + tx, 0, w, menus[m].n);
        adopt(screen, box);
        for (k = 0; k < menus[m].n; k++) {
            obj(n, G_STRING, menus[m].items[k].text, 0, k, w, 1);
            if (!menus[m].items[k].scan && !menus[m].items[k].ascii)
                tree[n].ob_state = DISABLED;
            item_of[n] = &menus[m].items[k];
            adopt(box, n++);
        }
        /* Les accessoires (6 places) ne sont pas des commandes. */
        if (m == 0)
            for (k = 2; k < menus[m].n; k++) tree[box + 1 + k].ob_state = 0;
        tx += (int)strlen(menus[m].title);
    }
    tree[n - 1].ob_flags = LASTOB;
    for (i = 0; i < n; i++) rsrc_obfix(tree, (short)i);
    /* La racine et la barre font la largeur de l'ecran. */
    tree[0].ob_width = tree[1].ob_width = tree[screen].ob_width = gem_scr_w;
    tree[0].ob_height = gem_scr_h;
}

/* ---- Entrees ---- */

void in_init(void)
{
    build_menu();
    menu_bar(tree, 1);
    wind_update(BEG_MCTRL);
    mctrl = 1;
}

void in_exit(void)
{
    if (mctrl) wind_update(END_MCTRL);
    mctrl = 0;
    menu_bar(tree, 0);
}

void in_menu(int on)
{
    menu_on = (short)on;
    if (on && mctrl) {
        wind_update(END_MCTRL);
        mctrl = 0;
    } else if (!on && !mctrl) {
        wind_update(BEG_MCTRL);
        mctrl = 1;
    }
}

static void as_key(EVENT *e, short scan, short ascii)
{
    e->type = EV_KEY;
    e->scan = scan;
    e->ascii = ascii;
    e->shift = 0;
}

/* Un message de l'AES : traite ici, ou change en evenement du coeur. */
static void message(const short *msg, EVENT *e)
{
    switch (msg[0]) {
    case WM_REDRAW:
        if (msg[3] == gem_wh) gem_redraw(msg[4], msg[5], msg[6], msg[7]);
        break;
    case WM_TOPPED:
    case WM_NEWTOP:
        if (msg[3] == gem_wh) wind_set(gem_wh, WF_TOP, 0, 0, 0, 0);
        break;
    case WM_MOVED:
        if (msg[3] == gem_wh) {
            short x, y, w, h;
            wind_get(gem_wh, WF_CURRXYWH, &x, &y, &w, &h);
            wind_set(gem_wh, WF_CURRXYWH, msg[4], msg[5], w, h);
            gem_window_moved();
        }
        break;
    case WM_CLOSED:
        if (msg[3] == gem_wh && menu_on) as_key(e, 0, 'Q');
        break;
    case AP_TERM:
        if (menu_on) as_key(e, 0, 'Q');
        break;
    case MN_SELECTED:
        menu_tnormal(tree, msg[3], 1);
        if (menu_on && msg[4] > 0 && msg[4] < NOBJ && item_of[msg[4]]) {
            const ITEM *it = item_of[msg[4]];
            if (it->scan || it->ascii) as_key(e, it->scan, it->ascii);
        }
        break;
    }
}

static void gem_event(EVENT *e, long timer)
{
    GEMEV ev;
    e->type = EV_NONE;
    evnt_multi(MU_KEYBD | MU_BUTTON | MU_MESAG | MU_TIMER, timer, &ev);
    if (ev.which & MU_MESAG) message(ev.msg, e);
    if (e->type != EV_NONE) return;
    if (ev.which & MU_KEYBD) {
        e->type = EV_KEY;
        e->scan = (short)((ev.key >> 8) & 0xff);
        e->ascii = (short)(ev.key & 0xff);
        e->shift = (short)(ev.kstate & 0x0f);
        return;
    }
    if (ev.which & MU_BUTTON) {
        short right = (ev.button & 2) != 0;
        evnt_release();
        if (ev.mx < gem_wx || ev.my < gem_wy ||
            ev.mx >= gem_wx + gem_ww || ev.my >= gem_wy + scr_rows * scr_cell_h)
            return;
        e->type = right ? EV_RCLICK : EV_CLICK;
        e->x = (short)((ev.mx - gem_wx) / 8);
        e->y = (short)((ev.my - gem_wy) / scr_cell_h);
    }
}

void in_poll(EVENT *e)
{
    gem_event(e, 0);
    if (e->type == EV_NONE) in_idle_polls++;
}

void in_wait(EVENT *e)
{
    for (;;) {
        scr_flush();
        /* 20 ms : le compteur d'attente avance (les bancs s'en servent). */
        gem_event(e, 20);
        if (e->type != EV_NONE) return;
        in_idle_polls++;
    }
}

int in_escape(void)
{
    int esc = 0;
    while (Bconstat(2)) {
        long k = Bconin(2);
        if (((k >> 16) & 0xff) == SC_ESC) esc = 1;
    }
    return esc;
}
