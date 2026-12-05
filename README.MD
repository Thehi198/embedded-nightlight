# MP3: From bare-metal to RTOS — Nightlight on FreeRTOS

## Video of working system

<https://photos.icloud.com/shared/album/09aWnIuQdEMo5SYjvpYZWAxZg/>

## Summary

The MP2 nightlight as three FreeRTOS tasks. It samples a photoresistor at 1.2 kHz, averages 60 samples, and sets a red LED's brightness 20 Hz.

## Project choice

I chose the nightlight because its bare-metal design put all of the work inside one interrupt. This seemed like a clear pattern to be executed in an RTOS framework.

The work splits into three activities with different priorities

- **Hard deadline:** Each half of the ADC buffer must be read before the DMA overwrites (every 50 ms).
- **Soft deadline:** The LED should follow the light. A late update is ok.
- **No deadline:** Reporting the state to a person can wait.

## Architecture diagram

![Nightlight architecture: TIM2, ADC1 and the DMA buffer feed an interrupt that notifies the acquire task; acquire queues samples to control, which drives TIM3 PWM and publishes state to telemetry](docs/architecture-freertos.png)

The  ADC and DMA fill the buffer bypassing the CPU. Every 50 ms the interrupt notifies the acquire task, which queues one averaged sample for the control task. Control sets the LED duty and publishes its state to a mailbox that telemetry reads on its own schedule.

The control task also takes the UART mutex once at boot to print the self-test report.

## Design decisions

### Tasks and priorities

| Task | Priority | Wakes on | Stack used / allocated (words) |
|:-|:-|:-|:-|
| acquire | 3 | Task notification from the DMA interrupt, every 50 ms | 46 / 256 |
| control | 2 | A sample arriving on the queue | 166 / 512 |
| telemetry | 1 | `vTaskDelayUntil`, every 500 ms | 179 / 512 |
| idle | 0 | Nothing else ready | 128 allocated |

### Shared resources and communication

| Shared item | Between | Mechanism |
|:-|:-|:-|
| Buffer ready signal | DMA interrupt and acquire | Direct-to-task notification |
| Window means | acquire and control | Queue of 4, copied by value |
| System state | control and telemetry | Length-1 queue as a mailbox (`xQueueOverwrite` / `xQueuePeek`) |
| ADC DMA buffer | DMA and acquire | Acquire reads only the half |
| ADC channel, DAC, TIM3 compare register | control only | Single owner |
| Interrupt timestamp | DMA interrupt and acquire | One 32-bit word |

### Kernel configuration

- **Static allocation:** all the task, queue and mutex is statically allocated and the FreeRTOS heap is disabled.
- **Clock Source:** SysTick drives both the HAL tick and the 1 kHz kernel tick.

## Effect of RTOS

The original firmware and the FreeRTOS firmware were flashed in turn and timed with the CPU's cycle counter.

| Measure | Bare-metal | FreeRTOS |
|:-|:-|:-|
| DMA callback to PWM register written, min / mean / max (µs) | 13.97 / 13.98 / 14.04 | 28.3 / 28.4 / 28.5 |
| Time inside the DMA interrupt handler, min / mean / max (µs) | 16.5 / 16.7 / 16.9 | 5.2 / 5.4 / 5.6 |
| DMA interrupt priority | 0 | 5 |
| Flash, text + data (bytes) | 17,752 | 37,228 |
| Static RAM, data + bss (bytes) | 2,592 | 9,448 |
| Self-test duration (s) | 0.45 | 0.9 |

### Observed changes

- **Output latency doubled, from 14.0 to 28.4 µs.** A window now needs to hit a notification, a queue  and two switches before the PWM register is written. It is technically invisible for this usecase.
- **Memory grew: flash 2.1 times, static RAM 3.6 times.** Flash went from 17 MB to 37 MB, of which the FreeRTOS kernel is ~9 MB and the UART driver ~2 MB. Static RAM went from 2 MB to 9 MB .

### New weaknesses and complexity

- **Stack sizes are a manual decision** with an overflow failure mode that did not exist before. These may have to be hand tuned in the future rather than being directly controlled by the compiler.
- **Priorities may fail silently.** The original's priority group 0 and interrupt priority 0 would both have violated the kernel's requirements.

### Self-test readings

The FreeRTOS self-test reads the same values as the previous implementation.

| DAC code | Bare-metal ADC | FreeRTOS ADC | Tolerance (LSB) |
|:-|:-|:-|:-|
| 300 | 281 | 281 | 23 |
| 750 | 738 | 738 | 26 |
| 1200 | 1194 | 1195 | 28 |
| 1650 | 1654 | 1654 | 30 |
| 2100 | 2111 | 2112 | 32 |
| 2550 | 2568 | 2568 | 35 |
| 3000 | 3024 | 3024 | 37 |
| 3450 | 3479 | 3479 | 39 |
| 3800 | 3835 | 3835 | 41 |
