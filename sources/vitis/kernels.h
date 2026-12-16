/* FISIER GENERAT AUTOMAT de tools/gen_kernels.py - nu il edita manual. */
#ifndef KERNELS_H
#define KERNELS_H

#define NUM_KERNELS 10

typedef struct {
    const char *name;
    signed char c[25];   /* coeficienti 5x5, rand cu rand */
    int div;             /* impartitor de normalizare */
    int absf;            /* 1 = valoare absoluta */
} kernel_t;

static const kernel_t KERNELS[NUM_KERNELS] = {
    /* 0 */ { "identitate_3x3", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, 1, 0 },
    /* 1 */ { "box_blur_3x3", { 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0 }, 9, 0 },
    /* 2 */ { "gaussian_3x3", { 0, 0, 0, 0, 0, 0, 1, 2, 1, 0, 0, 2, 4, 2, 0, 0, 1, 2, 1, 0, 0, 0, 0, 0, 0 }, 16, 0 },
    /* 3 */ { "sharpen_3x3", { 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, -1, 5, -1, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0 }, 1, 0 },
    /* 4 */ { "sobel_x_3x3", { 0, 0, 0, 0, 0, 0, -1, 0, 1, 0, 0, -2, 0, 2, 0, 0, -1, 0, 1, 0, 0, 0, 0, 0, 0 }, 1, 1 },
    /* 5 */ { "sobel_y_3x3", { 0, 0, 0, 0, 0, 0, -1, -2, -1, 0, 0, 0, 0, 0, 0, 0, 1, 2, 1, 0, 0, 0, 0, 0, 0 }, 1, 1 },
    /* 6 */ { "laplacian_3x3", { 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, -4, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 }, 1, 1 },
    /* 7 */ { "contur_3x3", { 0, 0, 0, 0, 0, 0, -1, -1, -1, 0, 0, -1, 8, -1, 0, 0, -1, -1, -1, 0, 0, 0, 0, 0, 0 }, 1, 0 },
    /* 8 */ { "box_blur_5x5", { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, 25, 0 },
    /* 9 */ { "gaussian_5x5", { 1, 4, 6, 4, 1, 4, 16, 24, 16, 4, 6, 24, 36, 24, 6, 4, 16, 24, 16, 4, 1, 4, 6, 4, 1 }, 256, 0 },
};

#endif
