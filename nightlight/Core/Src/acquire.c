#include "app.h"

#include "main.h"

#define NOTIFY_FIRST_HALF   (1UL << 0)
#define NOTIFY_SECOND_HALF  (1UL << 1)
#define NOTIFY_ALL          (NOTIFY_FIRST_HALF | NOTIFY_SECOND_HALF)

extern ADC_HandleTypeDef hadc1;

static uint16_t s_adc_buffer[ADC_BUFFER_LEN];

static volatile uint32_t s_irq_cycles;

static StaticTask_t s_task_cb;
static StackType_t  s_task_stack[TASK_STACK_ACQUIRE];

static void notify_from_isr(uint32_t half)
{
    BaseType_t higher_priority_task_woken = pdFALSE;

    s_irq_cycles = DWT->CYCCNT;
    xTaskNotifyFromISR(g_acquire_task, half, eSetBits, &higher_priority_task_woken);
    portYIELD_FROM_ISR(higher_priority_task_woken);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        notify_from_isr(NOTIFY_FIRST_HALF);
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        notify_from_isr(NOTIFY_SECOND_HALF);
    }
}

static uint16_t window_mean(const uint16_t *samples)
{
    uint32_t sum = 0U;
    for (uint32_t i = 0U; i < ADC_WINDOW_LEN; i++) {
        sum += samples[i];
    }

    uint32_t mean = (sum + ADC_WINDOW_LEN / 2U) / ADC_WINDOW_LEN;
    if (mean < 1U) {
        mean = 1U;
    }
    if (mean > ADC_FULL_SCALE - 1U) {
        mean = ADC_FULL_SCALE - 1U;
    }
    return (uint16_t)mean;
}

static void acquire_task(void *arg)
{
    (void)arg;
    uint32_t overruns = 0U;
    uint32_t dropped  = 0U;

    for (;;) {
        uint32_t halves = 0U;
        xTaskNotifyWait(0U, NOTIFY_ALL, &halves, portMAX_DELAY);

        if ((halves & NOTIFY_ALL) == NOTIFY_ALL) {
            overruns++;
            continue;
        }

        const uint16_t *window = (halves & NOTIFY_FIRST_HALF) != 0U
                                     ? &s_adc_buffer[0]
                                     : &s_adc_buffer[ADC_WINDOW_LEN];

        sample_msg_t msg = {
            .tick       = xTaskGetTickCount(),
            .irq_cycles = s_irq_cycles,
            .overruns   = overruns,
            .dropped    = dropped,
            .mean_code  = window_mean(window),
        };

        if (xQueueSend(g_sample_queue, &msg, 0U) != pdTRUE) {
            dropped++;
        }
    }
}

void acquire_task_create(void)
{
    g_acquire_task = xTaskCreateStatic(acquire_task, "acquire", TASK_STACK_ACQUIRE,
                                       NULL, TASK_PRIO_ACQUIRE, s_task_stack, &s_task_cb);
    configASSERT(g_acquire_task != NULL);
}

void acquire_stop(void)
{
    (void)HAL_ADC_Stop_DMA(&hadc1);
}

void acquire_select_channel(uint32_t adc_channel)
{
    ADC_ChannelConfTypeDef config = {
        .Channel      = adc_channel,
        .Rank         = 1U,
        .SamplingTime = ADC_SAMPLETIME_480CYCLES,
    };

    acquire_stop();

    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) {
        Error_Handler();
    }

    xQueueReset(g_sample_queue);

    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)s_adc_buffer, ADC_BUFFER_LEN) != HAL_OK) {
        Error_Handler();
    }
}
