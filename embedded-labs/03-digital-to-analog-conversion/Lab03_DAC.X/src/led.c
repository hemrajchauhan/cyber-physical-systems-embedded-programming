#include "led.h"
#include "types.h"

void led_initialize(void)
{
    /* Configure the five Flex-UI LEDs as outputs. */
    CLEARBIT(LED1_TRIS);
    Nop();
    CLEARBIT(LED2_TRIS);
    Nop();
    CLEARBIT(LED3_TRIS);
    Nop();
    CLEARBIT(LED4_TRIS);
    Nop();
    CLEARBIT(LED5_TRIS);
    Nop();
}
