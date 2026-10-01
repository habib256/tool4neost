/*
 * gem.h -- les appels AES et VDI de la version GEM (trap #2), sans
 * bibliotheque : seulement ceux dont TOSFC a besoin.
 */
#ifndef GEM_H
#define GEM_H

typedef struct {
    void *fd_addr;              /* 0 = l'ecran */
    short fd_w, fd_h, fd_wdwidth, fd_stand, fd_nplanes, fd_r1, fd_r2, fd_r3;
} MFDB;

typedef struct {
    short ob_next, ob_head, ob_tail;
    unsigned short ob_type, ob_flags, ob_state;
    const void *ob_spec;
    short ob_x, ob_y, ob_width, ob_height;
} OBJECT;

/* Objets */
#define G_BOX     20
#define G_IBOX    25
#define G_STRING  28
#define G_TITLE   32
#define LASTOB    0x20
#define DISABLED  0x08

/* Evenements */
#define MU_KEYBD  0x01
#define MU_BUTTON 0x02
#define MU_MESAG  0x10
#define MU_TIMER  0x20

#define MN_SELECTED 10
#define WM_REDRAW   20
#define WM_TOPPED   21
#define WM_CLOSED   22
#define WM_MOVED    28
#define WM_NEWTOP   29
#define AP_TERM     50

/* Fenetres */
#define W_NAME    0x01
#define W_CLOSER  0x02
#define W_MOVER   0x08
#define WF_NAME       2
#define WF_WORKXYWH   4
#define WF_CURRXYWH   5
#define WF_TOP        10
#define WF_FIRSTXYWH  11
#define WF_NEXTXYWH   12
#define WC_BORDER 0
#define WC_WORK   1

#define END_UPDATE 0
#define BEG_UPDATE 1
#define END_MCTRL  2
#define BEG_MCTRL  3

#define M_ARROW 0
#define M_BUSY  2
#define M_OFF   256
#define M_ON    257

#define FMD_FINISH 3
#define MD_REPLACE 1

typedef struct {
    short which;                /* MU_... survenus */
    short mx, my, button, kstate, key, clicks;
    short msg[8];
} GEMEV;

short appl_init(void);
short appl_exit(void);
/* timer en millisecondes ; boutons : n'importe lequel enfonce. */
void  evnt_multi(short flags, long timer, GEMEV *ev);
/* Attend que les boutons soient relaches. */
void  evnt_release(void);
short menu_bar(OBJECT *tree, short show);
short menu_tnormal(OBJECT *tree, short title, short normal);
short form_alert(short def, const char *text);
short form_dial(short mode, short x, short y, short w, short h);
short graf_handle(short *wchar, short *hchar, short *wbox, short *hbox);
short graf_mouse(short mode);
short wind_create(short kind, short x, short y, short w, short h);
short wind_open(short h, short x, short y, short w, short hh);
short wind_close(short h);
short wind_delete(short h);
short wind_get(short h, short field, short *x, short *y, short *w, short *hh);
short wind_set(short h, short field, short a, short b, short c, short d);
short wind_set_str(short h, short field, const char *s);
short wind_update(short mode);
short wind_calc(short type, short kind, short x, short y, short w, short h,
                short *ox, short *oy, short *ow, short *oh);
short rsrc_obfix(OBJECT *tree, short obj);

/* VDI. work_out : 57 mots. */
short v_opnvwk(short phys, short *work_out);
void  v_clsvwk(short handle);
void  vrt_cpyfm(short handle, short mode, const short *pxy, MFDB *src, MFDB *dst,
                short fg, short bg);

#endif
