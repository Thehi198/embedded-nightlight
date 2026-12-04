#include "log.h"

#include <stdarg.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "semphr.h"

#include "main.h"

#define LOG_LINE_MAX      192U
#define LOG_TX_TIMEOUT_MS 100U

extern UART_HandleTypeDef huart2;

static SemaphoreHandle_t s_mutex;
static StaticSemaphore_t s_mutex_cb;
static char              s_line[LOG_LINE_MAX];

void log_init(void)
{
    s_mutex = xSemaphoreCreateMutexStatic(&s_mutex_cb);
    configASSERT(s_mutex != NULL);
    vQueueAddToRegistry(s_mutex, "uart");
}

void log_printf(const char *format, ...)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    va_list args;
    va_start(args, format);
    int length = vsnprintf(s_line, sizeof(s_line), format, args);
    va_end(args);

    if (length > 0) {
        if ((size_t)length >= sizeof(s_line)) {
            length = (int)sizeof(s_line) - 1;
        }
        (void)HAL_UART_Transmit(&huart2, (const uint8_t *)s_line, (uint16_t)length,
                                LOG_TX_TIMEOUT_MS);
    }

    xSemaphoreGive(s_mutex);
}
