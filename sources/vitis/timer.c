#include "timer.h"
#include "xparameters.h"
#include "xtmrctr.h"
#include "xstatus.h"

static XTmrCtr tmr;
static u32 elapsed;

int initTimer(void)
{
    int st;
#ifdef SDT
    st = XTmrCtr_Initialize(&tmr, XPAR_XTMRCTR_0_BASEADDR);
#else
    st = XTmrCtr_Initialize(&tmr, XPAR_TMRCTR_0_DEVICE_ID);
#endif
    if (st != XST_SUCCESS)
        return XST_FAILURE;
    XTmrCtr_SetOptions(&tmr, 0, 0);     /* numara crescator, fara reincarcare, fara intreruperi */
    return XST_SUCCESS;
}

void startTimer(void)
{
    XTmrCtr_Reset(&tmr, 0);
    XTmrCtr_Start(&tmr, 0);
}

void stopTimer(void)
{
    XTmrCtr_Stop(&tmr, 0);
    elapsed = XTmrCtr_GetValue(&tmr, 0);
}

u32 getElapsedTicks(void)
{
    return elapsed;
}

u32 getElapsedMicros(void)
{
    return elapsed / (TIMER_FREQ_HZ / 1000000U);
}

double getElapsedTimeInSeconds(void)
{
    return (double)elapsed / (double)TIMER_FREQ_HZ;
}
