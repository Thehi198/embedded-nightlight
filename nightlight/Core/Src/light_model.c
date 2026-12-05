#include "light_model.h"

#include <math.h>

#include "app_config.h"

static float s_ln_r_bright;
static float s_ln_r_span;

void light_model_init(void)
{
    s_ln_r_bright = logf(R_BRIGHT_OHMS);
    s_ln_r_span   = logf(R_DARK_OHMS) - s_ln_r_bright;
}

float light_ldr_ohms(uint16_t adc_code)
{
    return R_DIV_OHMS * (float)(ADC_FULL_SCALE - adc_code) / (float)adc_code;
}

float light_darkness(float ldr_ohms)
{
    float d = (logf(ldr_ohms) - s_ln_r_bright) / s_ln_r_span;
    if (d < 0.0f) {
        d = 0.0f;
    }
    if (d > 1.0f) {
        d = 1.0f;
    }
    return d;
}

uint16_t light_pwm_duty(float darkness)
{
    return (uint16_t)(darkness * (float)PWM_MAX + 0.5f);
}
