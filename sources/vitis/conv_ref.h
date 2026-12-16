/* Modelul software de referinta al convolutiei 2D.
 * Face EXACT aceeasi aritmetica ca acceleratorul hardware (bit-exact),
 * deci rezultatele HW si SW trebuie sa fie identice pixel cu pixel.
 * Folosit si pe PC (generare vectori de test) si pe ARM (aplicatia Vitis). */
#ifndef CONV_REF_H
#define CONV_REF_H

#include <stdint.h>

/* Aplica kernel-ul kid pe un singur pixel, avand fereastra 5x5 (25 de pixeli). */
uint8_t conv_pixel(const uint8_t win[25], int kid);

/* Convolutie pe toata imaginea (w x h, rand cu rand, de sus in jos).
 * Marginile sunt tratate cu zero-padding; iesirea are aceeasi dimensiune. */
void conv_ref(const uint8_t *in, uint8_t *out, int w, int h, int kid);

#endif
