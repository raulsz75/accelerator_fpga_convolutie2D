#include "conv_ref.h"
#include "kernels.h"

uint8_t conv_pixel(const uint8_t win[25], int kid)
{
    const kernel_t *k;
    int32_t acc = 0;
    int i;

    if (kid < 0 || kid >= NUM_KERNELS)
        kid = 0;                       /* ID necunoscut -> identitate (ca in hardware) */
    k = &KERNELS[kid];

    for (i = 0; i < 25; i++)
        acc += (int32_t)k->c[i] * (int32_t)win[i];

    if (k->absf && acc < 0)
        acc = -acc;

    if (k->div > 1) {
        /* normalizare: impartire intreaga cu rotunjire (in hardware: impartitor
           cu refacerea restului partial) */
        if (acc < 0)
            return 0;
        acc = (acc + k->div / 2) / k->div;
    }

    if (acc < 0)
        return 0;
    if (acc > 255)
        return 255;
    return (uint8_t)acc;
}

void conv_ref(const uint8_t *in, uint8_t *out, int w, int h, int kid)
{
    uint8_t win[25];
    int x, y, dy, dx;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            for (dy = -2; dy <= 2; dy++) {
                for (dx = -2; dx <= 2; dx++) {
                    int yy = y + dy, xx = x + dx;
                    uint8_t p = 0;
                    if (yy >= 0 && yy < h && xx >= 0 && xx < w)
                        p = in[yy * w + xx];
                    win[(dy + 2) * 5 + (dx + 2)] = p;
                }
            }
            out[y * w + x] = conv_pixel(win, kid);
        }
    }
}
