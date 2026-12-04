#include "selftest.h"

#include "app.h"
#include "log.h"
#include "main.h"

extern DAC_HandleTypeDef hdac;

static const uint16_t s_codes[SELFTEST_STEPS] = {
    300U, 750U, 1200U, 1650U, 2100U, 2550U, 3000U, 3450U, 3800U,
};

static uint16_t tolerance_lsb(uint16_t code)
{
    return (uint16_t)((21400U + 5U * code + 999U) / 1000U);
}

static bool next_window(sample_msg_t *sample)
{
    return xQueueReceive(g_sample_queue, sample, pdMS_TO_TICKS(SAMPLE_TIMEOUT_MS)) == pdTRUE;
}

bool selftest_run(selftest_step_t results[SELFTEST_STEPS])
{
    bool all_pass = true;

    if (HAL_DAC_Start(&hdac, DAC_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
    acquire_select_channel(ADC_CHANNEL_LOOPBACK);

    for (uint32_t i = 0U; i < SELFTEST_STEPS; i++) {
        const uint16_t code = s_codes[i];
        sample_msg_t   sample = {0};

        HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, code);

        bool ok = next_window(&sample) && next_window(&sample);

        selftest_step_t *r = &results[i];
        r->code      = code;
        r->measured  = ok ? sample.mean_code : 0U;
        r->error     = (int16_t)((int32_t)r->measured - (int32_t)code);
        r->tolerance = tolerance_lsb(code);
        r->pass      = ok && ((r->error < 0 ? -r->error : r->error) <= (int16_t)r->tolerance);

        all_pass = all_pass && r->pass;
    }

    acquire_stop();
    (void)HAL_DAC_Stop(&hdac, DAC_CHANNEL_1);
    return all_pass;
}

void selftest_report(const selftest_step_t results[SELFTEST_STEPS], bool passed)
{
    log_printf("selftest: DAC code, ADC measured, error, tolerance (LSB)\r\n");
    for (uint32_t i = 0U; i < SELFTEST_STEPS; i++) {
        const selftest_step_t *r = &results[i];
        log_printf("selftest: %4u %4u %+4d %3u %s\r\n",
                   (unsigned)r->code, (unsigned)r->measured, (int)r->error,
                   (unsigned)r->tolerance, r->pass ? "ok" : "FAIL");
    }
    log_printf("selftest: %s\r\n", passed ? "PASS" : "FAIL");
}
