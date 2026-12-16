/* Masurarea timpului de executie cu AXI Timer (ca in laboratorul 10).
 * Utilizare:
 *     startTimer();
 *     ... codul masurat ...
 *     stopTimer();
 *     t = getElapsedTimeInSeconds();      // sau getElapsedTicks() / getElapsedMicros()
 * Timer-ul numara cu ceasul AXI (FCLK_CLK0 = 100 MHz), deci un tick = 10 ns. */
#ifndef TIMER_H
#define TIMER_H

#include "xil_types.h"

#define TIMER_FREQ_HZ  100000000U   /* frecventa ceasului AXI Timer */

int    initTimer(void);
void   startTimer(void);
void   stopTimer(void);
u32    getElapsedTicks(void);           /* numar de cicli de 10 ns */
u32    getElapsedMicros(void);          /* microsecunde */
double getElapsedTimeInSeconds(void);

#endif
