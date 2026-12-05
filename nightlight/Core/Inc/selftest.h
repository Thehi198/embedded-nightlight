#ifndef SELFTEST_H
#define SELFTEST_H

#include <stdbool.h>
#include <stdint.h>

#define SELFTEST_STEPS 9U

typedef struct {
    uint16_t code;
    uint16_t measured;
    int16_t  error;
    uint16_t tolerance;
    bool     pass;
} selftest_step_t;

bool selftest_run(selftest_step_t results[SELFTEST_STEPS]);

void selftest_report(const selftest_step_t results[SELFTEST_STEPS], bool passed);

#endif
