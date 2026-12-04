#include "app.h"

#include "light_model.h"
#include "main.h"
#include "selftest.h"

extern TIM_HandleTypeDef htim3;

static StaticTask_t s_task_cb;
static StackType_t  s_task_stack[TASK_STACK_CONTROL];

static void publish(const nightlight_state_t *state)
{
    xQueueOverwrite(g_state_mailbox, state);
}

static void record_latency(nightlight_state_t *state, uint32_t irq_cycles)
{
    const uint32_t latency = DWT->CYCCNT - irq_cycles;

    state->latency_last = latency;
    state->latency_sum += latency;
    if (latency < state->latency_min) {
        state->latency_min = latency;
    }
    if (latency > state->latency_max) {
        state->latency_max = latency;
    }
}

static void control_task(void *arg)
{
    (void)arg;
    nightlight_state_t state = {
        .latency_min = UINT32_MAX,
        .selftest    = -1,
    };

#if ENABLE_DAC_SELFTEST
    {
        selftest_step_t results[SELFTEST_STEPS];
        const bool      passed = selftest_run(results);
        state.selftest = passed ? 1 : 0;
        selftest_report(results, passed);
    }
#endif

    acquire_select_channel(ADC_CHANNEL_SENSOR);

    for (;;) {
        sample_msg_t sample;

        if (xQueueReceive(g_sample_queue, &sample, pdMS_TO_TICKS(SAMPLE_TIMEOUT_MS)) != pdTRUE) {
            state.stalls++;
            publish(&state);
            continue;
        }

        state.adc_code = sample.mean_code;
        state.ldr_ohms = light_ldr_ohms(sample.mean_code);
        state.darkness = light_darkness(state.ldr_ohms);
        state.pwm_duty = light_pwm_duty(state.darkness);

        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, state.pwm_duty);
        record_latency(&state, sample.irq_cycles);

        state.tick     = sample.tick;
        state.overruns = sample.overruns;
        state.dropped  = sample.dropped;
        state.updates++;
        publish(&state);
    }
}

void control_task_create(void)
{
    g_control_task = xTaskCreateStatic(control_task, "control", TASK_STACK_CONTROL,
                                       NULL, TASK_PRIO_CONTROL, s_task_stack, &s_task_cb);
    configASSERT(g_control_task != NULL);
}
