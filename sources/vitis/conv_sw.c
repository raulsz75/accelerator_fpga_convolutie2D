#include "conv_sw.h"
#include "kernels.h"

#ifdef __ARM_NEON
#include <arm_neon.h>
#else
#include "neon_emul.h"      /* doar pentru testarea pe PC */
#endif

/* Normalizarea unui pixel (identica cu hardware-ul si cu conv_ref). */
#define NORMALIZE(acc, k, res)                                  \
    do {                                                        \
        int32_t a_ = (acc);                                     \
        if ((k)->absf && a_ < 0) a_ = -a_;                      \
        if ((k)->div > 1) {                                     \
            if (a_ < 0) a_ = 0;                                 \
            else a_ = (a_ + (k)->div / 2) / (k)->div;           \
        }                                                       \
        if (a_ < 0) a_ = 0;                                     \
        if (a_ > 255) a_ = 255;                                 \
        (res) = (uint8_t)a_;                                    \
    } while (0)

/* Corpul convolutiei scalare. E scris o singura data si compilat de doua ori,
 * cu niveluri de optimizare diferite, ca sa compare acelasi algoritm. */
#define CONV_SCALAR_BODY                                                    \
    const kernel_t *k;                                                      \
    int x, y, dy, dx;                                                       \
    if (kid < 0 || kid >= NUM_KERNELS) kid = 0;                             \
    k = &KERNELS[kid];                                                      \
    for (y = 0; y < h; y++) {                                               \
        for (x = 0; x < w; x++) {                                           \
            int32_t acc = 0;                                                \
            for (dy = -2; dy <= 2; dy++) {                                  \
                int yy = y + dy;                                            \
                if (yy < 0 || yy >= h) continue;                            \
                for (dx = -2; dx <= 2; dx++) {                              \
                    int xx = x + dx;                                        \
                    if (xx < 0 || xx >= w) continue;                        \
                    acc += (int32_t)k->c[(dy + 2) * 5 + (dx + 2)] *         \
                           (int32_t)in[yy * w + xx];                        \
                }                                                           \
            }                                                               \
            NORMALIZE(acc, k, out[y * w + x]);                              \
        }                                                                   \
    }

__attribute__((optimize("O0")))
void conv_sw_O0(const uint8_t *in, uint8_t *out, int w, int h, int kid)
{
    CONV_SCALAR_BODY
}

__attribute__((optimize("O2")))
void conv_sw_O2(const uint8_t *in, uint8_t *out, int w, int h, int kid)
{
    CONV_SCALAR_BODY
}

/* ---------------------------------------------------------------------------
 * Varianta ARM NEON.
 * 1. Imaginea se copiaza intr-un buffer cu o margine de 2 pixeli de zero
 *    (zero-padding), ca bucla interioara sa nu mai verifice marginile.
 * 2. Pentru fiecare grup de 8 pixeli de iesire, fiecare coeficient nenul
 *    se aplica pe 8 pixeli odata:
 *       vld1_u8      - incarca 8 pixeli
 *       vmovl_u8     - ii extinde la 16 biti
 *       vmlal_n_s16  - acc(32 biti) += pixel * coeficient, pe 4 benzi
 * 3. Normalizarea (abs, impartire, saturare) se face apoi pe fiecare pixel.
 * ------------------------------------------------------------------------- */
#define PAD           2
#define PADBUF_BYTES  (192U * 1024U)   /* imaginea cu margini; imaginile au cel mult 128 KB */

static uint8_t padbuf[PADBUF_BYTES] __attribute__((aligned(16)));

__attribute__((optimize("O2")))
void conv_sw_neon(const uint8_t *in, uint8_t *out, int w, int h, int kid)
{
    const kernel_t *k;
    int pw = w + 2 * PAD + 8;          /* +8: citirile vectoriale de la capatul randului */
    int ph = h + 2 * PAD;
    int x, y, i, t;
    int ntap = 0;
    int16_t coef[25];
    int offs[25];
    uint8_t *pad = padbuf;

    if (kid < 0 || kid >= NUM_KERNELS)
        kid = 0;
    k = &KERNELS[kid];
    if ((unsigned long)pw * (unsigned long)ph > PADBUF_BYTES)
        return;                        /* imagine prea mare pentru buffer */

    /* 1. copia cu margini de zero */
    for (i = 0; i < pw * ph; i++)
        pad[i] = 0;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            pad[(y + PAD) * pw + (x + PAD)] = in[y * w + x];

    /* doar coeficientii nenuli (la kernel-urile 3x3 sunt 9 din 25) */
    for (t = 0; t < 25; t++) {
        if (k->c[t] != 0) {
            coef[ntap] = k->c[t];
            offs[ntap] = (t / 5) * pw + (t % 5);
            ntap++;
        }
    }

    for (y = 0; y < h; y++) {
        const uint8_t *row = &pad[y * pw];      /* coltul stanga-sus al ferestrei */
        for (x = 0; x < w; x += 8) {
            int32x4_t acc_lo = vdupq_n_s32(0);
            int32x4_t acc_hi = vdupq_n_s32(0);
            int32_t accs[8];
            int n = (w - x < 8) ? (w - x) : 8;
            for (t = 0; t < ntap; t++) {
                uint8x8_t p8 = vld1_u8(row + x + offs[t]);
                int16x8_t p16 = vreinterpretq_s16_u16(vmovl_u8(p8));
                acc_lo = vmlal_n_s16(acc_lo, vget_low_s16(p16), coef[t]);
                acc_hi = vmlal_n_s16(acc_hi, vget_high_s16(p16), coef[t]);
            }
            vst1q_s32(&accs[0], acc_lo);
            vst1q_s32(&accs[4], acc_hi);
            for (i = 0; i < n; i++)
                NORMALIZE(accs[i], k, out[y * w + x + i]);
        }
    }
}
