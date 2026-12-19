/*
 * scrint.h -- ce que screen.c partage avec les deux pilotes d'ecran
 * (screen_st.c, screen_gem.c), et rien d'autre.
 */
#ifndef SCRINT_H
#define SCRINT_H

#include "screen.h"

/* Ce qui est a l'ecran, pour ne redessiner que les cellules changees. Le
 * bit 7 de scr_drawn_att marque la cellule du pointeur (screen_st.c). */
extern unsigned char scr_drawn_chr[SCR_ROWS * SCR_COLS];
extern unsigned char scr_drawn_att[SCR_ROWS * SCR_COLS];
/* 16 octets par caractere, une ligne de points par octet. */
extern unsigned char scr_font[256 * 16];

/* Charge la police de la ROM a scr_cell_h lignes et dessine les glyphes des
 * cadres ; rend les variables Line-A. */
void *scr_load_font(void);

#endif
