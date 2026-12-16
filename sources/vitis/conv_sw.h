/* Variantele software ale convolutiei, rulate pe ARM pentru comparatia cu hardware-ul.
 * Toate dau exact acelasi rezultat ca acceleratorul (aceeasi aritmetica).
 *   conv_sw_O0   - C scalar, compilat FARA optimizari (-O0)
 *   conv_sw_O2   - acelasi cod C scalar, compilat cu optimizari (-O2)
 *   conv_sw_neon - varianta vectoriala ARM NEON (laboratorul 10): 8 pixeli odata
 * Imaginea: w x h pixeli, rand cu rand, de sus in jos. */
#ifndef CONV_SW_H
#define CONV_SW_H

#include <stdint.h>

void conv_sw_O0(const uint8_t *in, uint8_t *out, int w, int h, int kid);
void conv_sw_O2(const uint8_t *in, uint8_t *out, int w, int h, int kid);
void conv_sw_neon(const uint8_t *in, uint8_t *out, int w, int h, int kid);

#endif
