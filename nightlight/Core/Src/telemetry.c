#include "app.h"

#include <stdbool.h>

#include "log.h"
#include "main.h"

static StaticTask_t s_task_cb;
static StackType_t  s_task_stack[TASK_STACK_TELEMETRY];

static uint32_t cycles_to_tenth_us(uint64_t cycles)
{
    return (uint32_t)(cycles * 10000000ULL / SystemCoreClock);
}

static void print_state(const nightlight_state_t *s, TickType_t now)
{
    const bool stale = (now - s->tick) > pdMS_TO_TICKS(STATE_STALE_MS);

    uint32_t lat_min = 0U, lat_mean = 0U, lat_max = 0U;
    if (s->updates > 0U) {
        lat_min  = cycles_to_tenth_us(s->latency_min);
        lat_mean = cycles_to_tenth_us(s->latency_sum / s->updates);
        lat_max  = cycles_to_tenth_us(s->latency_max);
    }
    const uint32_t dark_permille = (uint32_t)(s->darkness * 1000.0f + 0.5f);

    log_printf("t=%lu adc=%u r=%lu dark=%lu.%lu duty=%u n=%lu "
               "lat_us=%lu.%lu/%lu.%lu/%lu.%lu ovr=%lu drop=%lu stall=%lu st=%d "
               "stk=%lu/%lu/%lu%s\r\n",
               (unsigned long)now, (unsigned)s->adc_code, (unsigned long)s->ldr_ohms,
               (unsigned long)(dark_permille / 10U), (unsigned long)(dark_permille % 10U),
               (unsigned)s->pwm_duty, (unsigned long)s->updates,
               (unsigned long)(lat_min / 10U), (unsigned long)(lat_min % 10U),
               (unsigned long)(lat_mean / 10U), (unsigned long)(lat_mean % 10U),
               (unsigned long)(lat_max / 10U), (unsigned long)(lat_max % 10U),
               (unsigned long)s->overruns, (unsigned long)s->dropped,
               (unsigned long)s->stalls, (int)s->selftest,
               (unsigned long)uxTaskGetStackHighWaterMark(g_acquire_task),
               (unsigned long)uxTaskGetStackHighWaterMark(g_control_task),
               (unsigned long)uxTaskGetStackHighWaterMark(g_telemetry_task),
               stale ? " STALE" : "");
}

static void telemetry_task(void *arg)
{
    (void)arg;
    TickType_t next_wake = xTaskGetTickCount();

    log_printf("\r\nnightlight: FreeRTOS %s, %lu Hz tick, core %lu Hz\r\n",
               tskKERNEL_VERSION_NUMBER, (unsigned long)configTICK_RATE_HZ,
               (unsigned long)SystemCoreClock);

    for (;;) {
        vTaskDelayUntil(&next_wake, pdMS_TO_TICKS(TELEMETRY_PERIOD_MS));

        nightlight_state_t state;
        if (xQueuePeek(g_state_mailbox, &state, 0U) == pdTRUE) {
            print_state(&state, xTaskGetTickCount());
        } else {
            log_printf("t=%lu waiting for first sample\r\n",
                       (unsigned long)xTaskGetTickCount());
        }
    }
}

void telemetry_task_create(void)
{
    g_telemetry_task = xTaskCreateStatic(telemetry_task, "telemetry", TASK_STACK_TELEMETRY,
                                         NULL, TASK_PRIO_TELEMETRY, s_task_stack, &s_task_cb);
    configASSERT(g_telemetry_task != NULL);
}
