/* ============================================================================
 * Aplicatia bare-metal pentru acceleratorul de convolutie 2D (Zybo Z7-10)
 * Saptamana 6: verificare + masurarea performantei.
 * ----------------------------------------------------------------------------
 * Pentru fiecare imagine IN1.BMP, IN2.BMP, IN3.BMP de pe cardul SD
 * (BMP grayscale, 8 biti/pixel) si pentru fiecare kernel:
 *   1. HARDWARE: configurare prin AXI GPIO + transfer AXI DMA dus-intors,
 *      sfarsitul semnalat prin intrerupere. Se masoara cu AXI Timer
 *      (ca in laboratorul 10) timpul TOTAL (GPIO + cache + DMA + calcul),
 *      mediat pe REPS_HW rulari, iar din accelerator se citeste numarul de
 *      cicli ai calculului propriu-zis.
 *   2. SOFTWARE pe ARM, aceeasi convolutie in 3 variante, fiecare cronometrata:
 *      C scalar -O0, C scalar -O2, ARM NEON.
 *   3. Verificare: toate rezultatele trebuie sa fie identice cu modelul de
 *      referinta (conv_ref), pixel cu pixel.
 *   4. Rezultatul hardware se salveaza pe SD ca R<n>K<k>.BMP, iar toate
 *      masuratorile intr-un fisier REZ_N<npix>.CSV (npix = varianta hardware:
 *      4, 2 sau 1 pixeli/ciclu, citita din accelerator).
 * Toti timpii sunt in "tick-uri" de 10 ns (ceasul de 100 MHz).
 * ==========================================================================*/
#include <stdio.h>
#include <string.h>
#include "xparameters.h"
#include "xil_printf.h"
#include "xil_cache.h"
#include "xil_exception.h"
#include "xstatus.h"
#include "xaxidma.h"
#include "xgpio.h"
#include "xscugic.h"
#include "ff.h"

#include "kernels.h"
#include "conv_ref.h"
#include "conv_sw.h"
#include "timer.h"

/* 1 = sfarsitul transferului DMA prin intrerupere, 0 = prin polling */
#define USE_INTERRUPTS   1
/* de cate ori se repeta rularea hardware (se raporteaza media) */
#define REPS_HW          10

/* limitele hardware-ului (vezi conv2d_axis: 5 bancuri x 4096 cuvinte) */
#define HW_MAX_W         1020
#define HW_MAX_H         1023
#define HW_BANK_WORDS    4096

#define MAX_IMAGE_BYTES  (128U * 1024U)
#define MAX_BMP_HEADER   4096U
#define IO_CHUNK         4096U

/* ID-ul intreruperii: IRQ_F2P[0] = 61 pe Zynq-7000 */
#if defined(XPAR_FABRIC_AXI_DMA_0_S2MM_INTROUT_INTR)
#define RX_INTR_ID XPAR_FABRIC_AXI_DMA_0_S2MM_INTROUT_INTR
#elif defined(XPAR_FABRIC_AXIDMA_0_S2MM_INTROUT_VEC_ID)
#define RX_INTR_ID XPAR_FABRIC_AXIDMA_0_S2MM_INTROUT_VEC_ID
#else
#define RX_INTR_ID 61U
#endif

/* buffere in DDR, aliniate la 64 de octeti (linia de cache) */
static u8 in_buf[MAX_IMAGE_BYTES]   __attribute__((aligned(64)));
static u8 hw_buf[MAX_IMAGE_BYTES]   __attribute__((aligned(64)));
static u8 ref_buf[MAX_IMAGE_BYTES]  __attribute__((aligned(64)));
static u8 sw_buf[MAX_IMAGE_BYTES]   __attribute__((aligned(64)));
static u8 bmp_header[MAX_BMP_HEADER];

static FATFS   fatfs;
static FIL     csv;
static int     csv_open = 0;
static XAxiDma dma;
static XGpio   gpio;
static XScuGic gic;

static volatile int rx_done = 0;
static volatile int rx_error = 0;

/* ------------------------------------------------------------------------- */
/* utilitare BMP / SD (ca in laborator)                                       */
/* ------------------------------------------------------------------------- */
static u32 rd_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u16 rd_u16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static int citeste(FIL *f, u8 *dest, u32 bytes)
{
    while (bytes > 0U) {
        UINT n = 0;
        UINT chunk = (bytes > IO_CHUNK) ? IO_CHUNK : (UINT)bytes;
        if (f_read(f, dest, chunk, &n) != FR_OK || n != chunk)
            return XST_FAILURE;
        dest += chunk;
        bytes -= chunk;
    }
    return XST_SUCCESS;
}

static int scrie(FIL *f, const u8 *src, u32 bytes)
{
    while (bytes > 0U) {
        UINT n = 0;
        UINT chunk = (bytes > IO_CHUNK) ? IO_CHUNK : (UINT)bytes;
        if (f_write(f, src, chunk, &n) != FR_OK || n != chunk)
            return XST_FAILURE;
        src += chunk;
        bytes -= chunk;
    }
    return XST_SUCCESS;
}

typedef struct {
    u32 offset;     /* unde incep pixelii in fisier (antet + paleta) */
    u32 width;
    u32 height;
    u32 stride;     /* latimea randului, multiplu de 4 (= latimea trimisa la HW) */
    int top_down;   /* 1 daca randurile sunt stocate de sus in jos */
} bmp_info_t;

/* Citeste un BMP grayscale 8 biti in in_buf (randul 0 = randul de sus). */
static int citeste_bmp(const char *nume, bmp_info_t *bi)
{
    FIL f;
    u8 h54[54];
    s32 hh;
    u32 r, x;

    if (f_open(&f, nume, FA_READ) != FR_OK)
        return XST_FAILURE;
    if (citeste(&f, h54, 54U) != XST_SUCCESS || h54[0] != 'B' || h54[1] != 'M') {
        xil_printf("  %s nu este un fisier BMP\r\n", nume);
        f_close(&f);
        return XST_FAILURE;
    }
    bi->offset = rd_u32(&h54[10]);
    bi->width  = rd_u32(&h54[18]);
    hh         = (s32)rd_u32(&h54[22]);
    bi->top_down = (hh < 0);
    bi->height = (u32)(hh < 0 ? -hh : hh);
    bi->stride = (bi->width + 3U) & ~3U;

    if (rd_u16(&h54[28]) != 8 || rd_u32(&h54[30]) != 0) {
        xil_printf("  %s: doar BMP grayscale 8 biti, necomprimat\r\n", nume);
        f_close(&f);
        return XST_FAILURE;
    }
    if (bi->offset < 54U || bi->offset > MAX_BMP_HEADER || bi->width == 0U || bi->height == 0U ||
        bi->stride * bi->height > MAX_IMAGE_BYTES) {
        xil_printf("  %s: dimensiuni nesuportate\r\n", nume);
        f_close(&f);
        return XST_FAILURE;
    }
    /* limita bancurilor BRAM: ceil(H/5) * (stride/4) cuvinte per banc */
    if (bi->stride > HW_MAX_W || bi->height > HW_MAX_H ||
        ((bi->height + 4U) / 5U) * (bi->stride / 4U) > HW_BANK_WORDS) {
        xil_printf("  %s: %dx%d e prea mare pentru memoria acceleratorului\r\n",
                   nume, (int)bi->width, (int)bi->height);
        f_close(&f);
        return XST_FAILURE;
    }

    /* antetul complet (inclusiv paleta) se pastreaza pentru fisierele de iesire */
    memcpy(bmp_header, h54, 54);
    if (citeste(&f, &bmp_header[54], bi->offset - 54U) != XST_SUCCESS) {
        f_close(&f);
        return XST_FAILURE;
    }

    /* pixelii: in fisier randurile au deja lungimea stride */
    for (r = 0; r < bi->height; r++) {
        u32 dst_row = bi->top_down ? r : (bi->height - 1U - r);
        u8 *row = &in_buf[dst_row * bi->stride];
        if (citeste(&f, row, bi->stride) != XST_SUCCESS) {
            f_close(&f);
            return XST_FAILURE;
        }
        for (x = bi->width; x < bi->stride; x++)
            row[x] = 0;            /* completarea = zero-padding la marginea dreapta */
    }
    f_close(&f);
    return XST_SUCCESS;
}

static int scrie_bmp(const char *nume, const bmp_info_t *bi, const u8 *img)
{
    FIL f;
    u32 r;
    if (f_open(&f, nume, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return XST_FAILURE;
    if (scrie(&f, bmp_header, bi->offset) != XST_SUCCESS) {
        f_close(&f);
        return XST_FAILURE;
    }
    for (r = 0; r < bi->height; r++) {
        u32 src_row = bi->top_down ? r : (bi->height - 1U - r);
        if (scrie(&f, &img[src_row * bi->stride], bi->stride) != XST_SUCCESS) {
            f_close(&f);
            return XST_FAILURE;
        }
    }
    f_close(&f);
    return XST_SUCCESS;
}

/* numarul de pixeli diferiti (doar pe latimea reala a imaginii) */
static u32 diferente(const u8 *a, const u8 *b, const bmp_info_t *bi)
{
    u32 x, y, d = 0;
    for (y = 0; y < bi->height; y++)
        for (x = 0; x < bi->width; x++)
            if (a[y * bi->stride + x] != b[y * bi->stride + x])
                d++;
    return d;
}

/* ------------------------------------------------------------------------- */
/* DMA, GPIO, intreruperi                                                     */
/* ------------------------------------------------------------------------- */
static void rx_isr(void *ref)
{
    XAxiDma *d = (XAxiDma *)ref;
    u32 irq = XAxiDma_IntrGetIrq(d, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_IntrAckIrq(d, irq, XAXIDMA_DEVICE_TO_DMA);
    if (irq & XAXIDMA_IRQ_ERROR_MASK)
        rx_error = 1;
    if (irq & XAXIDMA_IRQ_IOC_MASK)
        rx_done = 1;
}

static int init_dma(void)
{
    XAxiDma_Config *cfg;
#ifdef SDT
    cfg = XAxiDma_LookupConfig(XPAR_XAXIDMA_0_BASEADDR);
#else
    cfg = XAxiDma_LookupConfig(XPAR_AXIDMA_0_DEVICE_ID);
#endif
    if (cfg == NULL || XAxiDma_CfgInitialize(&dma, cfg) != XST_SUCCESS)
        return XST_FAILURE;
    if (XAxiDma_HasSg(&dma))
        return XST_FAILURE;
    XAxiDma_IntrDisable(&dma, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DMA_TO_DEVICE);
    XAxiDma_IntrDisable(&dma, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DEVICE_TO_DMA);
    return XST_SUCCESS;
}

static int init_gpio(void)
{
#ifdef SDT
    if (XGpio_Initialize(&gpio, XPAR_XGPIO_0_BASEADDR) != XST_SUCCESS)
#else
    if (XGpio_Initialize(&gpio, XPAR_GPIO_0_DEVICE_ID) != XST_SUCCESS)
#endif
        return XST_FAILURE;
    XGpio_SetDataDirection(&gpio, 1, 0x00000000);   /* canal 1: iesire (configuratie) */
    XGpio_SetDataDirection(&gpio, 2, 0xFFFFFFFF);   /* canal 2: intrare (status) */
    return XST_SUCCESS;
}

static int init_intr(void)
{
    XScuGic_Config *gc;
#ifdef SDT
    gc = XScuGic_LookupConfig(XPAR_XSCUGIC_0_BASEADDR);
#else
    gc = XScuGic_LookupConfig(XPAR_SCUGIC_SINGLE_DEVICE_ID);
#endif
    if (gc == NULL || XScuGic_CfgInitialize(&gic, gc, gc->CpuBaseAddress) != XST_SUCCESS)
        return XST_FAILURE;

    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);

    XScuGic_SetPriorityTriggerType(&gic, RX_INTR_ID, 0xA0, 0x3);   /* front crescator */
    if (XScuGic_Connect(&gic, RX_INTR_ID, (Xil_InterruptHandler)rx_isr, &dma) != XST_SUCCESS)
        return XST_FAILURE;
    XScuGic_Enable(&gic, RX_INTR_ID);
    Xil_ExceptionEnable();

    XAxiDma_IntrEnable(&dma, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DEVICE_TO_DMA);
    return XST_SUCCESS;
}

/* Convolutie in hardware: config prin GPIO + transfer DMA dus-intors.
 * status: [31:28] = NPIX (varianta hardware), [27:0] = cicli ai ultimei imagini */
static int conv_hw(u32 stride, u32 height, u32 kid, u32 *status)
{
    u32 bytes = stride * height;
    u32 cfg = (kid & 0xFU) | ((stride & 0x3FFU) << 4) | ((height & 0x3FFU) << 14);
    u32 timeout;

    XGpio_DiscreteWrite(&gpio, 1, cfg);

    Xil_DCacheFlushRange((INTPTR)in_buf, bytes);
    Xil_DCacheFlushRange((INTPTR)hw_buf, bytes);

    rx_done = 0;
    rx_error = 0;

    /* intai receptia (PL -> DDR), apoi transmisia (DDR -> PL) */
    if (XAxiDma_SimpleTransfer(&dma, (UINTPTR)hw_buf, bytes, XAXIDMA_DEVICE_TO_DMA) != XST_SUCCESS)
        return XST_FAILURE;
    if (XAxiDma_SimpleTransfer(&dma, (UINTPTR)in_buf, bytes, XAXIDMA_DMA_TO_DEVICE) != XST_SUCCESS)
        return XST_FAILURE;

    timeout = 100000000U;
#if USE_INTERRUPTS
    while (!rx_done && !rx_error && --timeout) { }
#else
    while (XAxiDma_Busy(&dma, XAXIDMA_DEVICE_TO_DMA) && --timeout) { }
#endif
    while (XAxiDma_Busy(&dma, XAXIDMA_DMA_TO_DEVICE) && timeout) { --timeout; }

    if (rx_error || timeout == 0U) {
        xil_printf("  EROARE DMA (%s)\r\n", rx_error ? "eroare raportata" : "timeout");
        return XST_FAILURE;
    }

    Xil_DCacheInvalidateRange((INTPTR)hw_buf, bytes);
    *status = XGpio_DiscreteRead(&gpio, 2);
    return XST_SUCCESS;
}

/* ------------------------------------------------------------------------- */
/* afisare: tick-uri de 10 ns -> microsecunde cu 2 zecimale                   */
/* ------------------------------------------------------------------------- */
static void print_us(const char *eticheta, u32 ticks)
{
    xil_printf("    %s %8d.%02d us", eticheta, (int)(ticks / 100U), (int)(ticks % 100U));
}

/* raport cu o zecimala, ex. 1234 / 10 -> "123.4x" */
static void print_speedup(u32 t_sw, u32 t_hw)
{
    u32 r10 = (t_hw == 0U) ? 0U : (u32)(((unsigned long long)t_sw * 10ULL) / t_hw);
    xil_printf("   speedup %6d.%dx", (int)(r10 / 10U), (int)(r10 % 10U));
}

/* throughput in Mpixeli/s cu o zecimala: pixeli / (ticks * 10 ns) */
static void print_mpix(u32 pixeli, u32 ticks)
{
    u32 r10 = (ticks == 0U) ? 0U : (u32)(((unsigned long long)pixeli * 1000ULL) / ticks);
    xil_printf("   %5d.%d Mpix/s", (int)(r10 / 10U), (int)(r10 % 10U));
}

static void csv_line(const char *linie)
{
    UINT n;
    if (csv_open)
        f_write(&csv, linie, (UINT)strlen(linie), &n);
}

/* ------------------------------------------------------------------------- */
int main(void)
{
    static const char *intrari[] = { "IN1.BMP", "IN2.BMP", "IN3.BMP" };
    int nimg, k, r, imagini = 0, erori_totale = 0;
    u32 npix = 0;
    char linie[256];

    Xil_DCacheEnable();
    xil_printf("\r\n=== Accelerator convolutie 2D - verificare si masurare performanta ===\r\n");

    if (f_mount(&fatfs, "0:/", 1) != FR_OK) {
        xil_printf("EROARE: nu pot monta cardul SD\r\n");
        return XST_FAILURE;
    }
    if (init_dma() != XST_SUCCESS || init_gpio() != XST_SUCCESS || initTimer() != XST_SUCCESS) {
        xil_printf("EROARE: initializare DMA / GPIO / Timer\r\n");
        return XST_FAILURE;
    }
#if USE_INTERRUPTS
    if (init_intr() != XST_SUCCESS) {
        xil_printf("EROARE: initializare intreruperi\r\n");
        return XST_FAILURE;
    }
#endif

    for (nimg = 0; nimg < 3; nimg++) {
        bmp_info_t bi;
        u32 pixeli;

        if (citeste_bmp(intrari[nimg], &bi) != XST_SUCCESS) {
            xil_printf("%s: lipseste sau nu poate fi citit - sarit\r\n", intrari[nimg]);
            continue;
        }
        imagini++;
        pixeli = bi.stride * bi.height;
        xil_printf("\r\n%s: %d x %d pixeli (%d procesati, cu completarea randurilor)\r\n",
                   intrari[nimg], (int)bi.width, (int)bi.height, (int)pixeli);

        for (k = 0; k < NUM_KERNELS; k++) {
            char nume_out[16];
            u32 status = 0, cicli, t_hw = 0, t_o0, t_o2, t_neon;
            u32 d_hw, d_o0, d_o2, d_neon;
            unsigned long long suma = 0;
            int ok;

            /* --- referinta (necronometrata) --- */
            conv_ref(in_buf, ref_buf, (int)bi.stride, (int)bi.height, k);

            /* --- hardware: media pe REPS_HW rulari, timpul total vazut de ARM --- */
            for (r = 0; r < REPS_HW; r++) {
                startTimer();
                if (conv_hw(bi.stride, bi.height, (u32)k, &status) != XST_SUCCESS)
                    break;
                stopTimer();
                suma += getElapsedTicks();
            }
            if (r != REPS_HW) {
                erori_totale++;
                continue;
            }
            t_hw  = (u32)(suma / REPS_HW);
            cicli = status & 0x0FFFFFFFU;          /* calculul propriu-zis, in cicli de 10 ns */
            npix  = status >> 28;
            d_hw  = diferente(hw_buf, ref_buf, &bi);

            /* --- software pe ARM --- */
            startTimer();
            conv_sw_O0(in_buf, sw_buf, (int)bi.stride, (int)bi.height, k);
            stopTimer();
            t_o0 = getElapsedTicks();
            d_o0 = diferente(sw_buf, ref_buf, &bi);

            startTimer();
            conv_sw_O2(in_buf, sw_buf, (int)bi.stride, (int)bi.height, k);
            stopTimer();
            t_o2 = getElapsedTicks();
            d_o2 = diferente(sw_buf, ref_buf, &bi);

            startTimer();
            conv_sw_neon(in_buf, sw_buf, (int)bi.stride, (int)bi.height, k);
            stopTimer();
            t_neon = getElapsedTicks();
            d_neon = diferente(sw_buf, ref_buf, &bi);

            ok = (d_hw == 0U && d_o0 == 0U && d_o2 == 0U && d_neon == 0U);
            if (!ok)
                erori_totale++;

            /* --- imaginea rezultata (hardware) pe SD: R<imagine>K<kernel>.BMP --- */
            nume_out[0] = 'R';
            nume_out[1] = (char)('1' + nimg);
            nume_out[2] = 'K';
            nume_out[3] = (char)('0' + k);
            strcpy(&nume_out[4], ".BMP");
            if (scrie_bmp(nume_out, &bi, hw_buf) != XST_SUCCESS)
                xil_printf("  nu pot scrie %s\r\n", nume_out);

            /* --- afisare pe UART --- */
            xil_printf("  kernel %d (%s) -> %s  %s\r\n", k, KERNELS[k].name, nume_out,
                       ok ? "OK (toate rezultatele identice)" : "DIFERENTE!");
            if (!ok)
                xil_printf("    pixeli diferiti: HW %d, O0 %d, O2 %d, NEON %d\r\n",
                           (int)d_hw, (int)d_o0, (int)d_o2, (int)d_neon);
            print_us("HW pur   :", cicli);  xil_printf("  (%d cicli)", (int)cicli);
            print_mpix(pixeli, cicli);      xil_printf("\r\n");
            print_us("HW total :", t_hw);   print_mpix(pixeli, t_hw); xil_printf("\r\n");
            print_us("SW -O0   :", t_o0);   print_speedup(t_o0, t_hw);   xil_printf("\r\n");
            print_us("SW -O2   :", t_o2);   print_speedup(t_o2, t_hw);   xil_printf("\r\n");
            print_us("SW NEON  :", t_neon); print_speedup(t_neon, t_hw); xil_printf("\r\n");

            /* --- fisierul CSV (se deschide la primul rezultat, cand stim NPIX) --- */
            if (!csv_open) {
                char nume_csv[16];
                strcpy(nume_csv, "REZ_N0.CSV");
                nume_csv[5] = (char)('0' + (npix % 10U));
                if (f_open(&csv, nume_csv, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
                    csv_open = 1;
                    csv_line("npix,imagine,latime,inaltime,pixeli_procesati,kernel,nume_kernel,"
                             "cicli_hw_pur,ticks_hw_total,ticks_sw_O0,ticks_sw_O2,ticks_sw_neon,ok\r\n");
                    xil_printf("  (masuratorile se scriu in %s)\r\n", nume_csv);
                } else {
                    xil_printf("  nu pot crea %s\r\n", nume_csv);
                }
            }
            snprintf(linie, sizeof(linie), "%u,%s,%u,%u,%u,%d,%s,%u,%u,%u,%u,%u,%d\r\n",
                     (unsigned)npix, intrari[nimg], (unsigned)bi.width, (unsigned)bi.height,
                     (unsigned)pixeli, k, KERNELS[k].name, (unsigned)cicli, (unsigned)t_hw,
                     (unsigned)t_o0, (unsigned)t_o2, (unsigned)t_neon, ok);
            csv_line(linie);
        }
    }

    if (csv_open)
        f_close(&csv);

    xil_printf("\r\n=== REZULTAT: varianta hardware NPIX=%d, %d imagini, %s ===\r\n", (int)npix, imagini,
               (imagini > 0 && erori_totale == 0) ? "TOATE TESTELE OK" : "EXISTA ERORI");
    xil_printf("(tick = 10 ns; HW total = GPIO + cache + DMA + calcul, media pe %d rulari)\r\n", REPS_HW);
    f_mount(NULL, "0:/", 0);
    return 0;
}
