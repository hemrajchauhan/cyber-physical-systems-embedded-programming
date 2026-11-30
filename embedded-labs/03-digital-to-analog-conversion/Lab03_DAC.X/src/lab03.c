#include "lab03.h"

#include <xc.h>

/* Keep FCY before libpic30.h: delay/library routines depend on this value. */
#define FCY 12800000UL
#include <libpic30.h>

#include "types.h"
#include "lcd.h"
#include "led.h"

/* --------------------------------------------------------------------------
 * Flex-UI board connections (Lab Manual, Table 7)
 * -------------------------------------------------------------------------- */
#define DAC_CS_TRIS       TRISDbits.TRISD8
#define DAC_SDI_TRIS      TRISBbits.TRISB10
#define DAC_SCK_TRIS      TRISBbits.TRISB11
#define DAC_LDAC_TRIS     TRISBbits.TRISB13

/* Use LAT registers for output writes; PORT registers are for pin reads. */
#define DAC_CS_LAT        LATDbits.LATD8
#define DAC_SDI_LAT       LATBbits.LATB10
#define DAC_SCK_LAT       LATBbits.LATB11
#define DAC_LDAC_LAT      LATBbits.LATB13

/* RB10, RB11 and RB13 must be configured as digital pins on both ADCs. */
#define DAC_SDI_AD1       AD1PCFGLbits.PCFG10
#define DAC_SCK_AD1       AD1PCFGLbits.PCFG11
#define DAC_LDAC_AD1      AD1PCFGLbits.PCFG13
#define DAC_SDI_AD2       AD2PCFGLbits.PCFG10
#define DAC_SCK_AD2       AD2PCFGLbits.PCFG11
#define DAC_LDAC_AD2      AD2PCFGLbits.PCFG13

/* MCP4822 command words, channel A, active mode.
 * VREF = 2.048 V. Gain 1x: VOUT = VREF * D / 4096.
 * Gain 2x: VOUT = 2 * VREF * D / 4096 = D / 1000.
 * 1.0 V: gain 1x, D=2000; 2.5 V: gain 2x, D=2500;
 * 3.5 V: gain 2x, D=3500.
 */
#define DAC_CMD_1V        0x37D0u
#define DAC_CMD_2V5       0x19C4u
#define DAC_CMD_3V5       0x1DACu

/* --------------------------------------------------------------------------
 * Timer1: 100 ms interrupt tick (10 interrupts per second)
 * --------------------------------------------------------------------------
 * FCY = 12.8 MHz. With a 1:256 prescaler, Timer1 runs at 50 kHz.
 * 5000 counts / 50,000 counts per second = 100 ms; PR1 = 5000 - 1 = 4999.
 * All assignment delays are exact multiples of 100 ms:
 *   500 ms = 5 ticks, 2000 ms = 20 ticks, 1000 ms = 10 ticks.
 */
#define TIMER1_PRESCALER       256UL
#define TIMER1_TICK_HZ         10UL
#define TIMER1_PERIOD          ((FCY / (TIMER1_PRESCALER * TIMER1_TICK_HZ)) - 1UL)

static volatile uint16_t timer1_100ms_ticks = 0u;

void timer_initialize(void)
{
    /* Stop Timer1 and disable its interrupt while configuring it. */
    T1CON = 0;
    IEC0bits.T1IE = 0;
    IFS0bits.T1IF = 0;

    TMR1 = 0;
    PR1 = (uint16_t)TIMER1_PERIOD;

    T1CONbits.TCS = 0;       /* Internal instruction-cycle clock (FCY). */
    T1CONbits.TGATE = 0;     /* Timer gate disabled. */
    T1CONbits.TCKPS = 3;     /* Prescaler 1:256. */
    T1CONbits.TSIDL = 0;     /* Continue operation in Idle mode. */

    timer1_100ms_ticks = 0u;
    IPC0bits.T1IP = 2;       /* Timer1 interrupt priority. */
    IFS0bits.T1IF = 0;
    IEC0bits.T1IE = 1;
    T1CONbits.TON = 1;       /* Start Timer1. */
}

void __attribute__((interrupt, no_auto_psv)) _T1Interrupt(void)
{
    ++timer1_100ms_ticks;
    IFS0bits.T1IF = 0;       /* Clear the interrupt flag. */
}

/* Wait for a requested number of 100 ms Timer1 periods.
 * Restart the timer phase at the beginning of each wait so the requested
 * delay is not shortened by the time elapsed since the previous interrupt.
 */
static void timer_wait_100ms_ticks(uint16_t ticks)
{
    /* Make the timer restart and software-counter reset atomic vs. the ISR. */
    IEC0bits.T1IE = 0;
    T1CONbits.TON = 0;
    TMR1 = 0u;
    timer1_100ms_ticks = 0u;
    IFS0bits.T1IF = 0;
    IEC0bits.T1IE = 1;
    T1CONbits.TON = 1;

    while (timer1_100ms_ticks < ticks)
    {
        ; /* Timer1 ISR advances the counter every 100 ms. */
    }
}

/* --------------------------------------------------------------------------
 * DAC initialization
 * -------------------------------------------------------------------------- */
void dac_initialize(void)
{
    /* Disable analog mode for the DAC communication pins. */
    SETBIT(DAC_SDI_AD1);
    Nop();
    SETBIT(DAC_SCK_AD1);
    Nop();
    SETBIT(DAC_LDAC_AD1);
    Nop();

    SETBIT(DAC_SDI_AD2);
    Nop();
    SETBIT(DAC_SCK_AD2);
    Nop();
    SETBIT(DAC_LDAC_AD2);
    Nop();

    /* Establish safe idle levels before changing the pins to outputs.
     * CS and LDAC are active-low; SCK and SDI idle low.
     */
    SETBIT(DAC_CS_LAT);
    Nop();
    CLEARBIT(DAC_SDI_LAT);
    Nop();
    CLEARBIT(DAC_SCK_LAT);
    Nop();
    SETBIT(DAC_LDAC_LAT);
    Nop();

    /* Configure CS, SDI, SCK and LDAC as outputs. */
    CLEARBIT(DAC_CS_TRIS);
    Nop();
    CLEARBIT(DAC_SDI_TRIS);
    Nop();
    CLEARBIT(DAC_SCK_TRIS);
    Nop();
    CLEARBIT(DAC_LDAC_TRIS);
    Nop();
}

/* Send one 16-bit MCP4822 command, MSB first, using software SPI.
 * The DAC samples SDI on the rising edge of SCK.
 */
static void dac_write(uint16_t command)
{
    uint8_t bit_count;

    CLEARBIT(DAC_CS_LAT);       /* Start frame: CS low. */
    Nop();

    for (bit_count = 0u; bit_count < 16u; ++bit_count)
    {
        /* Present the next data bit before the rising clock edge. */
        if ((command & 0x8000u) != 0u)
        {
            SETBIT(DAC_SDI_LAT);
        }
        else
        {
            CLEARBIT(DAC_SDI_LAT);
        }
        Nop();

        SETBIT(DAC_SCK_LAT);    /* Rising edge: DAC samples SDI. */
        Nop();
        CLEARBIT(DAC_SCK_LAT);
        Nop();

        command <<= 1;
    }

    SETBIT(DAC_CS_LAT);         /* End the 16-bit frame (CS inactive). */
    Nop();
    CLEARBIT(DAC_SDI_LAT);      /* Return SDI to its idle state. */
    Nop();

    /* LDAC is active-low. Pulse it to update the DAC output. */
    CLEARBIT(DAC_LDAC_LAT);
    Nop();
    Nop();
    SETBIT(DAC_LDAC_LAT);
    Nop();
}

/* Display DAC output and oscilloscope connection information. */
static void lcd_show_dac_stage(const char *voltage_text)
{
    lcd_clear();

    lcd_locate(0, 0);
    lcd_printf("Lab 03: DAC");

    lcd_locate(0, 1);
    lcd_printf("%s", voltage_text);

    lcd_locate(0, 3);
    lcd_printf("OSCILLOSCOPE:");

    lcd_locate(0, 4);
    lcd_printf("CH1 probe tip ->");

    lcd_locate(0, 5);
    lcd_printf("J3 PIN 5 (VOUTA)");

    lcd_locate(0, 6);
    lcd_printf("CH1 ground clip ->");

    lcd_locate(0, 7);
    lcd_printf("J3 PIN 8 (GND)");
}

/* --------------------------------------------------------------------------
 * Lab 03 sequence
 * -------------------------------------------------------------------------- */
void main_loop(void)
{
    for (;;)
    {
        lcd_show_dac_stage("DAC A: 1.00 V | 0.5 s");
        dac_write(DAC_CMD_1V);
        timer_wait_100ms_ticks(5u);     /* 5 x 100 ms = 500 ms. */

        lcd_show_dac_stage("DAC A: 2.50 V | 2.0 s");
        dac_write(DAC_CMD_2V5);
        timer_wait_100ms_ticks(20u);    /* 20 x 100 ms = 2000 ms. */

        lcd_show_dac_stage("DAC A: 3.50 V | 1.0 s");
        dac_write(DAC_CMD_3V5);
        timer_wait_100ms_ticks(10u);    /* 10 x 100 ms = 1000 ms. */

        /* Toggle LED1 once after all three conversions are complete. */
        TOGGLELED(LED1_PORT);
    }
}
