#ifndef LIGHT_MODEL_H
#define LIGHT_MODEL_H

#include <stdint.h>

void light_model_init(void);

float light_ldr_ohms(uint16_t adc_code);

float light_darkness(float ldr_ohms);

uint16_t light_pwm_duty(float darkness);

#endif
