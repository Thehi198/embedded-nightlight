# Nightlight: FreeRTOS Ambient Light Controller on STM32F446RE

## Overview

This nightlight measures room darkness with a photoresistor and fades in a red LED as the room gets darker. It runs on an STM32F446RE under FreeRTOS. Hardware (TIM2, ADC1, DMA) samples the sensor with no CPU involvement; three tasks average each sampling window, convert it to an LED brightness on a 16-bit PWM channel, and report the state over the ST-Link serial port. A DAC self-test verifies the ADC signal path at every boot using on-board traces.

The original bare-metal version (three LEDs, all processing in one interrupt callback) is in the git history before the FreeRTOS port. The demo video [docs/demo.mp4](docs/demo.mp4) and [docs/Schematic.png](docs/Schematic.png) show that version.

> **Status:** the FreeRTOS port builds cleanly but has not yet been run on the board.

## Circuit

![Schematic](docs/Schematic.png)

### Components

| Ref | Part | Value |
|:-|:-|:-|
| LDR1 | Photoresistor | Characterized below |
| R1 | Divider resistor | 15 kΩ |
| R2 | LED series resistor | 330 Ω |
| LED1 | LED | Red |

The schematic above still shows the original three-LED build. The FreeRTOS version uses only the LED on PA6; PA7 and PB0 are no longer driven.

### Pin map

| Signal | MCU pin | Nucleo header | Function |
|:-|:-|:-|:-|
| Sensor | PA0 | A0 (CN8) | ADC1_IN0 |
| Self-test loopback | PA4 | A2 (CN8), unconnected | DAC_OUT1 / ADC1_IN4 |
| Red LED | PA6 | D12 (CN5) | TIM3_CH1, AF2 |
| Telemetry TX / RX | PA2 / PA3 | ST-Link virtual COM port | USART2, AF7, 115200 8N1 |
| Sensor supply | 3V3 | CN6 | |
| Ground | GND | CN6 | |


### Divider design

ADC value rises with light.

$$c = 4096 \cdot \frac{R_{DIV}}{R_{LDR} + R_{DIV}}$$

For maximum voltage swing across the operating range, $R_{DIV} \approx \sqrt{R_{bright} R_{dark}}$.


## Sensor Characterization

### Method
LDR resistance was measured with a multimeter under different light sources of increasing brightness. 

![Resistance vs. intensity](docs/newcalibration.png)


The relationship is not linear. On log-log axes the data falls on a straight line, so the photoresistor follows a power law:

$$R = A \cdot L^{-\gamma}$$


Because $\ln R$ is linear in $\ln L$, and light intensity is roughly logarithmic, only the two calibration endpoints, max and min are needed

## System Architecture

```
 TIM2 ──TRGO──▶ ADC1 ──▶ DMA2 (120-sample circular buffer)
 1.2 kHz                   │ half / full interrupt, every 50 ms
                           │ task notification (one bit per half)
                           ▼
                    ┌──────────────┐  sample queue   ┌──────────────┐
                    │ acquire task │ ───────────────▶│ control task │──▶ TIM3 CH1 PWM ──▶ LED
                    │ priority 3   │  (4 × window    │ priority 2   │
                    └──────────────┘     mean)       └──────┬───────┘
                                                            │ state mailbox (overwrite)
                                                            ▼
                                                    ┌────────────────┐  UART mutex
                                                    │ telemetry task │ ───────────▶ USART2
                                                    │ priority 1     │
                                                    │ every 500 ms   │
                                                    └────────────────┘
```

The bare-metal diagram is kept at [docs/architecture.png](docs/architecture.png).

### Data flow

1. **TIM2** overflows every 833 µs. Each update event drives TRGO, which starts one ADC conversion in hardware.
2. **ADC1** converts PA0 with a 480-cycle sample time.
3. **DMA2 Stream 0** copies each result into a 120-entry circular buffer.
4. When either half of the buffer fills, the DMA raises an interrupt. The ISR records a timestamp and sends a task notification; it does no processing.
5. **The acquire task** averages the 60 samples of the completed half and puts the mean on the sample queue.
6. **The control task** converts the mean to resistance, maps it to darkness, writes TIM3 CCR1 and publishes the new state to a mailbox.
7. **The telemetry task** wakes every 500 ms, reads the mailbox and prints one line on USART2.
8. **TIM3** generates the PWM waveform continuously. The idle task sleeps in `__WFI()`.

### Tasks

| Task | Priority | Runs when | Why this priority |
|:-|:-|:-|:-|
| acquire | 3 | DMA interrupt notifies it (every 50 ms) | Must read the half-buffer before the DMA overwrites it |
| control | 2 | A sample arrives on the queue | Sets the LED; must not be delayed by printing |
| telemetry | 1 | Periodic, 500 ms | UART output is slow and not time-critical |
| idle | 0 | Nothing else is ready | Sleeps the core |

### Thread safety

| Shared item | Used by | Protection |
|:-|:-|:-|
| ADC DMA buffer | DMA (write), acquire task (read) | Task reads only the half the DMA is not filling; a late read is detected and discarded |
| Window means | acquire → control | Queue (copied by value) |
| System state | control → telemetry | Length-1 queue used as a mailbox: `xQueueOverwrite` / `xQueuePeek` |
| USART2 and print buffer | control (self-test report), telemetry | Mutex with priority inheritance |
| ADC channel, DAC, TIM3 CCR1 | control only | Single owner, no lock needed |

All kernel objects are statically allocated; there is no heap.

### Brightness mapping

Average ADC sample output is converted to resistance:

$$R = R_{DIV}\ \frac{4096 - c}{c}$$

The resistance is converted to a "darkness" value to be normalized and processed by the stage function

$$d = \frac{\ln R - \ln R_{bright}}{\ln R_{dark} - \ln R_{bright}}$$

This value was clamped betwene 0 and 1

Darkness sets the LED duty directly:

$$\text{CCR}_1 = 65535 \cdot d$$

Calibration: $R_{bright}$ = 2000 Ω, $R_{dark}$ = 80000 Ω (`Core/Inc/app_config.h`).

## Design Decisions

| Constant | Value | Rationale |
|:-|:-|:-|
| System clock | 180 MHz from internal HSI | Maximum rated speed |
| ADC clock | 22.5 MHz  | Fastest sample setting |
| Sampling rate | 1200 Hz | 60 samples per 50 ms |
| ADC sample time | 480 cycles | Arbitrary |
| Buffer | 120 samples, two halves | 20 Hz update rate. CPU reads the half DMA, other half is being written to.|
| PWM frequency | 1373 Hz | Arbitrary |
| Filtering | 60-sample average only | Average sample reduces jitter in PWM|
| Kernel tick | 1 kHz | Shared with the HAL tick on SysTick |
| ADC DMA interrupt priority | 5 | Highest priority allowed to call FreeRTOS `FromISR` functions |
| NVIC priority grouping | Group 4 | Required by the FreeRTOS Cortex-M port (was group 0) |

## Register Trace

Each CubeMX setting and the register field it writes. HAL source was used to find the fields

### ADC1

ADC1 converts the sensor on PA0 once per TIM2 trigger.

| CubeMX setting | Value | Register.field = value |
|:-|:-|:-|
| Clock Prescaler | PCLK2 / 4 | ADC_CCR.ADCPRE = 01 |
| Resolution | 12 bit | ADC_CR1.RES = 00 |
| Scan Conversion | Disabled | ADC_CR1.SCAN = 0 |
| Continuous Conversion | Disabled | ADC_CR2.CONT = 0 |
| Data Alignment | Right | ADC_CR2.ALIGN = 0 |
| DMA Continuous Requests | Enabled | ADC_CR2.DDS = 1 |
| DMA enable | (at start) | ADC_CR2.DMA = 1 |
| EOC Selection | Single conversion | ADC_CR2.EOCS = 1 |
| External Trigger | TIM2 TRGO | ADC_CR2.EXTSEL = 0110 |
| Trigger Edge | Rising | ADC_CR2.EXTEN = 01 |
| Number of Conversions | 1 | ADC_SQR1.L = 0000 |
| Rank 1 Channel | 0 | ADC_SQR3.SQ1 = 0 |
| Rank 1 Sample Time | 480 cycles | ADC_SMPR2.SMP0 = 111 |
| Self-test channel | 4 (flag only) | ADC_SQR3.SQ1 = 4, ADC_SMPR2.SMP4 = 111 |

### DMA2 Stream 0

DMA2 Stream 0 moves every ADC result into a 120-sample circular buffer and interrupts at each half.

| CubeMX setting | Value | Register.field = value |
|:-|:-|:-|
| Request | ADC1 | DMA_S0CR.CHSEL = 000 |
| Direction | Peripheral to memory | DMA_S0CR.DIR = 00 |
| Mode | Circular | DMA_S0CR.CIRC = 1 |
| Memory increment | On | DMA_S0CR.MINC = 1 |
| Peripheral increment | Off | DMA_S0CR.PINC = 0 |
| Data width | Half word | DMA_S0CR.PSIZE = 01, MSIZE = 01 |
| Priority | High | DMA_S0CR.PL = 10 |
| FIFO | Off | DMA_S0FCR.DMDIS = 0 |
| Length | 120 (at start) | DMA_S0NDTR = 120 |

### TIM2 (ADC trigger)

TIM2 paces the ADC at 1.2 kHz:

| CubeMX setting | Value | Register.field = value |
|:-|:-|:-|
| Prescaler | 74 | TIM2_PSC = 74 |
| Counter Period | 999 | TIM2_ARR = 999 |
| Counter Mode | Up | TIM2_CR1.DIR = 0 |
| Auto-reload preload | Enable | TIM2_CR1.ARPE = 1 |
| Trigger Event (TRGO) | Update | TIM2_CR2.MMS = 010 |

### TIM3 (LED PWM)

TIM3 drives the LED with 1373 Hz, 16-bit PWM. Only channel 1 is used in the FreeRTOS version.

| CubeMX setting | Value | Register.field = value |
|:-|:-|:-|
| Prescaler | 0 | TIM3_PSC = 0 |
| Counter Period | 65535 | TIM3_ARR = 0xFFFF |
| Auto-reload preload | Enable | TIM3_CR1.ARPE = 1 |
| PWM Mode | PWM mode 1 | TIM3_CCMR1.OC1M = 110 |
| Output compare preload | Enable | OC1PE = 1 |
| Polarity | High | TIM3_CCER.CC1P = 0 |
| Output enable | (at start) | TIM3_CCER.CC1E = 1 |
| Pin | AF2 | GPIOA_AFRL.AFRL6 = 0010 |

### DAC (self-test)

The DAC drives known voltages onto PA4 for the loopback self-test, which runs once at boot when `ENABLE_DAC_SELFTEST` is 1.

| CubeMX setting | Value | Register.field = value |
|:-|:-|:-|
| Output buffer | Enable | DAC_CR.BOFF1 = 0 |
| Trigger | None | DAC_CR.TEN1 = 0 |
| Enable | (at start) | DAC_CR.EN1 = 1 |
| Data | per step | DAC_DHR12R1 |

## Testing

### DAC self-test

With `ENABLE_DAC_SELFTEST = 1`, the control task switches ADC1 to channel 4 (PA4) at boot, steps the DAC through nine codes, and for each one discards a window and compares the mean of the next window with the code written. It then prints the table on USART2, switches back to the sensor on channel 0 and starts normal operation. Because the DAC and ADC share VREF+, the expected ADC code equals the DAC code.

 With the output buffer enabled, the DAC only swings from 0.2 V to $V_{DDA} - 0.2$ V (datasheet Table 85), about codes 248 to 3848, so codes near the rails are excluded.

**Tolerance.**:

| Source | Spec | LSB |
|:-|:-|:-|
| DAC offset | ±10 mV (Table 85) | ±12.4 |
| DAC gain | ±0.5% (Table 85) | ±0.005 × code |
| DAC INL | ±4 LSB (Table 85) | ±4 |
| ADC total unadjusted error | ±5 LSB (Table 76) | ±5 |

$$\text{tol}(n) = \lceil 21.4 + 0.005\,n \rceil\ \text{LSB}$$

**Results** (measured with the bare-metal version; to be repeated with the FreeRTOS version).

| DAC code | ADC measured | Error (LSB) | Tolerance (LSB) | Pass |
|:-|:-|:-|:-|:-|
| 300 | 281 | -19 | 23 | ✓ |
| 750 | 738 | -12 | 26 | ✓ |
| 1200 | 1194 | -6 | 28 | ✓ |
| 1650 | 1654 | 4 | 30 | ✓ |
| 2100 | 2111 | 11 | 32 | ✓ |
| 2550 | 2568 | 18 | 35 | ✓ |
| 3000 | 3024 | 24 | 37 | ✓ |
| 3450 | 3479 | 29 | 39 | ✓ |
| 3800 | 3835 | 35 | 41 | ✓ |

## Obstacles

The first run of the DAC  self-test failed. The DAC stepped from 300 to 3800, but the ADC read about 1699 counts for all nine steps. Since the reading did not  not move at all while the input sweeps the full range it meant that the the ADC was not looking at the DAC. 1699 counts corresponds to about 21 kΩ on the 15 kΩ divider, a normal room-light value for the photoresistor, so the ADC was most likely still sampling PA0 instead of PA4. Covering the sensor shifted the "measured" values, which confirmed it. In the STM32CubeIDE SFR view, ADC1_SQR3.SQ1 read 0 instead of 4.

The code that switches rank 1 to channel 4 was in `USER CODE BEGIN ADC1_Init 1`. That block runs before `HAL_ADC_Init` and before CubeMX's generated channel 0 configuration, so the generated code silently overwrote my setting every boot. 

In a CubeMX project, which USER CODE block a line goes in decides when it runs relative to the generated initialization. The source looked correct; only reading the register showed what the hardware was actually configured to do.

## Build and Run

1. In `nightlight/Core/Inc/app_config.h`, set `R_BRIGHT_OHMS` and `R_DARK_OHMS` to your calibration values, and `ENABLE_DAC_SELFTEST` to `1` to run the self-test at boot or `0` to skip it.
2. Build and flash, either from STM32CubeIDE (open the `nightlight` project) or from the command line with `arm-none-eabi-gcc` and OpenOCD:

   ```bash
   cd nightlight
   make
   make flash
   ```

3. Open the ST-Link virtual COM port at 115200 8N1. The self-test table is printed once, then one status line every 500 ms:

   ```
   t=<ms> adc=<code> r=<ohm> dark=<%> duty=<ccr> n=<updates> lat_us=<min>/<mean>/<max> ovr=<n> drop=<n> stall=<n> st=<selftest> stk=<free stack words per task>
   ```

`nightlight.ioc` still describes the bare-metal configuration (no FreeRTOS, no USART2, three PWM channels, priority group 0). Do not regenerate code from it without updating it first.

## Repository Structure

```
.
├── nightlight/
│   ├── Core/          CubeMX-generated startup code plus the application:
│   │                    app.c          kernel objects and task creation
│   │                    acquire.c      DMA callbacks and acquire task
│   │                    control.c      control task
│   │                    telemetry.c    telemetry task
│   │                    light_model.c  ADC code → resistance → darkness → duty
│   │                    selftest.c     DAC loopback self-test
│   │                    log.c          mutex-guarded UART printf
│   │                    rtos_hooks.c   idle and stack-overflow hooks
│   ├── Drivers/       HAL and CMSIS
│   ├── Middlewares/   FreeRTOS kernel V10.3.1
│   ├── Makefile       Command-line build
│   └── nightlight.ioc CubeMX configuration (bare-metal version)
├── calibration/       Raw data and plotting script
├── docs/              Schematic, plots, architecture diagram, demo video
└── README.MD
```