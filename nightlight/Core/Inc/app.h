#ifndef APP_H
#define APP_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "app_config.h"

typedef struct {
    TickType_t tick;
    uint32_t   irq_cycles;
    uint32_t   overruns;
    uint32_t   dropped;
    uint16_t   mean_code;
} sample_msg_t;

typedef struct {
    TickType_t tick;
    uint32_t   updates;
    uint32_t   stalls;
    uint32_t   overruns;
    uint32_t   dropped;
    uint32_t   latency_last;
    uint32_t   latency_min;
    uint32_t   latency_max;
    uint64_t   latency_sum;
    float      ldr_ohms;
    float      darkness;
    uint16_t   adc_code;
    uint16_t   pwm_duty;
    int8_t     selftest;
} nightlight_state_t;

extern QueueHandle_t g_sample_queue;

extern QueueHandle_t g_state_mailbox;

extern TaskHandle_t g_acquire_task;
extern TaskHandle_t g_control_task;
extern TaskHandle_t g_telemetry_task;

void app_start(void);

void acquire_task_create(void);
void control_task_create(void);
void telemetry_task_create(void);

void acquire_select_channel(uint32_t adc_channel);

void acquire_stop(void);

#endif
