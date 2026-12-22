#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "devicedata.h"
#include "io_platform.h"

LOG_MODULE_REGISTER(virtual_io, LOG_LEVEL_INF);
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct device *const sensor = DEVICE_DT_GET(DT_NODELABEL(die_temp));
static bool led_ready;
static K_MUTEX_DEFINE(io_lock);

void platform_lock(void) { k_mutex_lock(&io_lock, K_FOREVER); }
void platform_unlock(void) { k_mutex_unlock(&io_lock); }

void platform_init(void) {
    led_ready = gpio_is_ready_dt(&led) && gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) == 0;
    if (!led_ready) LOG_WRN("LED unavailable");
    if (!device_is_ready(sensor)) LOG_WRN("Die temperature unavailable");
}

int64_t platform_time_us(void) { return k_uptime_get() * 1000; }

bool platform_temperature(float *c) {
    struct sensor_value value;
    if (!device_is_ready(sensor) || sensor_sample_fetch(sensor) < 0 ||
        sensor_channel_get(sensor, SENSOR_CHAN_DIE_TEMP, &value) < 0) return false;
    *c = sensor_value_to_float(&value);
    return true;
}

void platform_output(const uint8_t *bytes) {
    if (led_ready) gpio_pin_set_dt(&led, bytes[0] & 1);
    LOG_HEXDUMP_INF(bytes, OUTPUT_SIZE, "Output");
}

void platform_status(const char *ms, const char *ns) {
    LOG_INF("MS=%s NS=%s", ms, ns);
}
