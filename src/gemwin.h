/*
 * gemwin.h -- la fenetre de la version GEM, partagee entre screen_gem.c
 * (dessin) et input_gem.c (evenements, menus).
 */
#ifndef GEMWIN_H
#define GEMWIN_H

extern short gem_ap;                            /* -1 : pas d'AES */
extern short gem_wh;                            /* fenetre, -1 si fermee */
extern short gem_wx, gem_wy, gem_ww, gem_wh_px; /* zone de travail */
extern short gem_dx, gem_dy, gem_dw, gem_dh;    /* bureau */
extern short gem_scr_w, gem_scr_h;

/* Redessine la partie (x, y, w, h) de l'ecran qui touche la fenetre. */
void gem_redraw(short x, short y, short w, short h);
/* Relit la zone de travail apres un deplacement. */
void gem_window_moved(void);

#endif
