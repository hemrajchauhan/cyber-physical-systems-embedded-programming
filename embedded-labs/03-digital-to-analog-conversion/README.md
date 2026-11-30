# Lab 03 — Digital-to-Analog Conversion (DAC)

MPLAB X project for the Flex-UI board and dsPIC33FJ256MC710. It controls the
MCP4822 DAC through software SPI and uses Timer1's interrupt to implement the
three required hold times.

## Assignment sequence

| DAC channel A output | Hold time | Timer1 ticks (100 ms each) |
|---:|---:|---:|
| 1.0 V | 500 ms | 5 |
| 2.5 V | 2000 ms | 20 |
| 3.5 V | 1000 ms | 10 |

The sequence repeats indefinitely. LED1 toggles once after each complete
three-voltage sequence.

## Timer implementation

The assignment PDF explicitly requires a Timer and its interrupt. Timer1 runs
from FCY = 12.8 MHz with a 1:256 prescaler, giving a 50 kHz timer clock.
PR1 = 4999 produces a 100 ms period (5000 timer counts). The ISR therefore runs at
10 Hz rather than 1000 Hz with a 1 ms tick. The three specified durations
are exact multiples of 100 ms, so the program waits for 5, 20, and 10 ticks.
This retains the required timer-interrupt method while reducing interrupt
frequency by a factor of ten.

## Hardware connections

| Signal | dsPIC pin |
|---|---|
| CS (active-low) | RD8 |
| SDI | RB10 |
| SCK | RB11 |
| LDAC (active-low) | RB13 |

For the oscilloscope measurement of DAC channel A, connect the probe tip to
J3 pin 5 (DAC CHAN A / VOUTA) and ground to J3 pin 8 (GND).

## DAC command values

The MCP4822 uses a 12-bit data field and a 2.048 V reference:

- 1.0 V: channel A, active mode, gain 1x, data 2000 (`0x37D0`)
- 2.5 V: channel A, active mode, gain 2x, data 2500 (`0x19C4`)
- 3.5 V: channel A, active mode, gain 2x, data 3500 (`0x1DAC`)

The 16-bit command is transmitted most-significant bit first. SDI is set up
before each rising SCK edge. CS frames the transfer and LDAC is pulsed low
after the transfer to update the output.

## Build and verification

1. Open `Lab03_DAC.X` in MPLAB X IDE.
2. Confirm the selected device is `dsPIC33FJ256MC710`.
3. Build with the configured XC16 toolchain (the original project specifies
   XC16 1.36).
4. Program the Flex-UI board and verify the three output levels and hold
   times with an oscilloscope.

The source has been statically reviewed against the assignment PDF, but it
has not been compiled with XC16 or tested on the physical board here.
