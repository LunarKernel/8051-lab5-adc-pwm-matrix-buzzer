# 8051 Lab 5: ADC, LED PWM, Matrix Display, and Buzzer Music

This project is a Keil C51 demo for an AT89C52/STC89C52-based 8051 lab.
It combines ADC sampling, PWM brightness control, LED matrix scanning, and
passive buzzer music playback in one program.

The firmware is designed for a 12 MHz clock and can be used in Proteus or on a
compatible 8051 development board.

## Features

| Feature | Behavior | Enable Switch |
| --- | --- | --- |
| ADC0832 + LED PWM | A potentiometer controls LED brightness | P3.2 |
| 8x8 LED matrix | Scrolls `HELLO 51` horizontally | P3.3 |
| Passive buzzer music | Plays a simplified `Ode to Joy` melody | P3.4 |

All three switches are active-low by default. Connect the switch input to GND
to enable the corresponding feature.

## Project Files

| Path | Description |
| --- | --- |
| `main.c` | Keil C51 source file for the full demo |
| `README.md` | English GitHub README |

## Hardware Pin Map

### ADC0832

| ADC0832 Pin | 8051 Pin |
| --- | --- |
| CS | P3.5 |
| CLK | P3.6 |
| DI/DO | P3.7 |
| CH0 | Potentiometer wiper |
| VCC | +5V |
| GND | GND |

Connect the two ends of the potentiometer to +5V and GND. Connect the wiper to
ADC0832 CH0.

### LED PWM

| Signal | 8051 Pin |
| --- | --- |
| PWM LED output | P1.0 |
| LED feature switch | P3.2 |

The default firmware assumes the LED turns on when P1.0 is high. Use a current
limiting resistor in series with the LED.

### Passive Buzzer

| Signal | 8051 Pin |
| --- | --- |
| Buzzer square-wave output | P1.1 |
| Music feature switch | P3.4 |

Use a passive buzzer. An active buzzer will not reproduce the melody correctly
because it contains its own oscillator.

### 8x8 LED Matrix

| Matrix Signal | 8051 Pin |
| --- | --- |
| COL0 to COL7 | P0.0 to P0.7 |
| ROW0 to ROW7 | P2.0 to P2.7 |
| Matrix feature switch | P3.3 |

The default firmware assumes active-low rows and active-high columns:

```c
#define MATRIX_ROW_ACTIVE_LOW  1
#define MATRIX_COL_ACTIVE_HIGH 1
```

Adjust these two macros if your Proteus component or development board uses a
different matrix polarity.

P0 is an open-drain port on the standard 8051, so external pull-up resistors are
recommended for real hardware. In Proteus, make sure P0 has a valid pull-up path
if the matrix does not light.

## Firmware Design

### Timer Usage

| Timer | Purpose |
| --- | --- |
| Timer0 | 100 us system tick, LED PWM, matrix scan timing, 1 ms application tick |
| Timer1 | Buzzer square-wave generation |

### ADC0832 Sampling

The ADC0832 driver reads CH0 and maps the 8-bit result to a PWM duty cycle from
0 to 100.

The read sequence explicitly skips the ADC0832 null bit after the control bits.
Without this step, the sampled value may appear to be roughly half of the
expected value.

### LED PWM

Timer0 runs every 100 us. A 100-step PWM counter creates an approximately
100 Hz LED PWM waveform. When P3.2 is disabled, the LED output is forced off and
ADC sampling for the LED feature is paused.

### LED Matrix Scrolling

The 8x8 matrix is refreshed by scanning one row every 1 ms. The display content
is shifted every 150 ms to create a horizontal scrolling effect.

When P3.3 is disabled, both matrix ports are driven to their off states. When
P3.3 is enabled again, the message restarts from the beginning.

### Buzzer Music

Timer1 is reloaded based on the active note frequency and toggles P1.1 to
generate a square wave. The melody is a simplified `Ode to Joy` sequence and one
loop lasts about 12.8 seconds.

When P3.4 is disabled, Timer1 stops and the buzzer output is forced low. When
P3.4 is enabled again, playback restarts from the first note.

## Build in Keil C51

1. Create or open a Keil C51 project.
2. Select an AT89C52/STC89C52-compatible target.
3. Add only `main.c` to the build target.
4. Set the oscillator frequency to 12 MHz.
5. Build the project and load the generated HEX file into Proteus or your board.

Do not add the older experiment `.c` files to the same target, or Keil will
report duplicate `main()` definitions.

## Demo Flow

1. Power on the board or Proteus simulation. All three features are off by
   default.
2. Close the P3.2 switch and rotate the potentiometer. The LED brightness should
   change smoothly.
3. Open P3.2, close P3.3, and watch the LED matrix scroll `HELLO 51`.
4. Open P3.3, close P3.4, and listen to the buzzer play the melody.
5. Close all three switches to show that the features can run together.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Keil reports duplicate `main()` | Remove older `.c` files from the target and keep only `main.c` |
| LED does not light | Check P1.0, LED polarity, current limiting resistor, and the P3.2 switch |
| LED brightness does not change | Check ADC0832 CH0, potentiometer wiring, P3.5/P3.6/P3.7 |
| Matrix does not light | Check P0 pull-ups, P2 row wiring, P3.3, and matrix polarity |
| Matrix image is inverted | Adjust `MATRIX_ROW_ACTIVE_LOW` and `MATRIX_COL_ACTIVE_HIGH` |
| Buzzer does not play | Use a passive buzzer and check P1.1 and P3.4 |
| Pitch is incorrect | Confirm 12 MHz clock and 12T timer mode |

## License

This lab code is provided for coursework and demonstration use.
