#include "app.h"

#include "light_model.h"
#include "log.h"
#include "main.h"

QueueHandle_t g_sample_queue;
QueueHandle_t g_state_mailbox;

TaskHandle_t g_acquire_task;
TaskHandle_t g_control_task;
TaskHandle_t g_telemetry_task;

static StaticQueue_t s_sample_queue_cb;
static uint8_t       s_sample_queue_storage[SAMPLE_QUEUE_LEN * sizeof(sample_msg_t)];

static StaticQueue_t s_state_mailbox_cb;
static uint8_t       s_state_mailbox_storage[sizeof(nightlight_state_t)];

static void cycle_counter_start(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

void app_start(void)
{
    cycle_counter_start();
    light_model_init();
    log_init();

    g_sample_queue = xQueueCreateStatic(SAMPLE_QUEUE_LEN, sizeof(sample_msg_t),
                                        s_sample_queue_storage, &s_sample_queue_cb);
    g_state_mailbox = xQueueCreateStatic(1U, sizeof(nightlight_state_t),
                                         s_state_mailbox_storage, &s_state_mailbox_cb);
    configASSERT(g_sample_queue != NULL);
    configASSERT(g_state_mailbox != NULL);
    vQueueAddToRegistry(g_sample_queue, "samples");
    vQueueAddToRegistry(g_state_mailbox, "state");

    acquire_task_create();
    control_task_create();
    telemetry_task_create();
}
