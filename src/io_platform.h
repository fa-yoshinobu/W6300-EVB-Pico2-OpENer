#pragma once
#include <stdint.h>
#include <stdbool.h>

void platform_init(void);
// Guards data shared by the OpENer thread and the USB I/O thread.
void platform_lock(void);
void platform_unlock(void);
int64_t platform_time_us(void);
bool platform_temperature(float *c);
void platform_output(const uint8_t *bytes);
void platform_status(const char *ms, const char *ns);
