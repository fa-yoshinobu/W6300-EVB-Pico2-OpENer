#include <errno.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/misc/pio_rpi_pico/pio_rpi_pico.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "w6300_frame.h"
#include "w6300_pio_program.h"

#define DT_DRV_COMPAT project_w6300_pio_spi
#define BUS DT_DRV_INST(0)
#define CS GPIO_DT_SPEC_GET_BY_IDX(BUS, cs_gpios, 0)
#define CLOCK_PIN DT_GPIO_PIN(BUS, clock_gpios)
#define DATA_PIN DT_GPIO_PIN_BY_IDX(BUS, data_gpios, 0)
#define DATA_MASK (UINT32_C(15) << DATA_PIN)
#define CLOCK_MASK BIT(CLOCK_PIN)
#define LANES (IS_ENABLED(CONFIG_W6300_PIO_QUAD) ? 4U : \
               IS_ENABLED(CONFIG_W6300_PIO_DUAL) ? 2U : 1U)

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) == 1);
BUILD_ASSERT(DT_GPIO_PIN_BY_IDX(BUS, data_gpios, 1) == DATA_PIN + 1);
BUILD_ASSERT(DT_GPIO_PIN_BY_IDX(BUS, data_gpios, 2) == DATA_PIN + 2);
BUILD_ASSERT(DT_GPIO_PIN_BY_IDX(BUS, data_gpios, 3) == DATA_PIN + 3);
BUILD_ASSERT(DATA_PIN + 3 < 32 && CLOCK_PIN < 32 && !(CLOCK_MASK & DATA_MASK));
PINCTRL_DT_DEFINE(BUS);
LOG_MODULE_REGISTER(w6300_pio, LOG_LEVEL_INF);

struct bus_data {
    PIO pio;
    size_t sm;
    unsigned tx_single, tx_wide, rx;
    struct k_mutex mutex;
};

struct transaction {
    struct bus_data *bus;
    uint32_t divider;
    int64_t deadline;
    uint32_t cs_delay;
};

static struct bus_data bus;
static const struct gpio_dt_spec cs = CS;

static int init(const struct device *dev)
{
    struct bus_data *data = dev->data;
    const struct device *pio_dev = DEVICE_DT_GET(DT_PARENT(BUS));
    if (!device_is_ready(pio_dev) || !gpio_is_ready_dt(&cs)) return -ENODEV;
    int rc = gpio_pin_configure_dt(&cs, GPIO_OUTPUT_INACTIVE);
    if (rc < 0) return rc;
    k_mutex_init(&data->mutex);
    data->pio = pio_rpi_pico_get_pio(pio_dev);
    rc = pio_rpi_pico_allocate_sm(pio_dev, &data->sm);
    if (rc < 0) return rc;

    const unsigned tx_wide = LANES == 1 ? 0 : PHASE_INSTRUCTIONS;
    const unsigned rx = tx_wide + PHASE_INSTRUCTIONS;
    uint16_t instructions[3 * PHASE_INSTRUCTIONS];
    w6300_make_phase(instructions, 0, 1, false);
    if (LANES > 1) w6300_make_phase(instructions, tx_wide, LANES, false);
    w6300_make_phase(instructions, rx, LANES, true);
    const pio_program_t program = {
        .instructions = instructions, .length = rx + PHASE_INSTRUCTIONS, .origin = -1,
    };
    int offset = pio_add_program(data->pio, &program);
    if (offset < 0) {
        pio_sm_unclaim(data->pio, data->sm);
        return offset;
    }
    data->tx_single = offset;
    data->tx_wide = offset + tx_wide;
    data->rx = offset + rx;

    pio_sm_set_pins_with_mask(data->pio, data->sm, 0, CLOCK_MASK | DATA_MASK);
    pio_sm_set_pindirs_with_mask(data->pio, data->sm, CLOCK_MASK, CLOCK_MASK | DATA_MASK);
    rc = pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(BUS), PINCTRL_STATE_DEFAULT);
    if (rc < 0) {
        pio_remove_program(data->pio, &program, offset);
        pio_sm_unclaim(data->pio, data->sm);
        return rc;
    }
    LOG_INF("W6300 PIO configured for %u data lane(s)", LANES);
    return rc;
}

static void start_phase(struct transaction *t, unsigned width, size_t bytes, bool receive)
{
    struct bus_data *data = t->bus;
    unsigned program = receive ? data->rx : (width == 1 ? data->tx_single : data->tx_wide);
    pio_sm_config cfg = pio_get_default_sm_config();
    sm_config_set_wrap(&cfg, program, program + PHASE_INSTRUCTIONS - 1);
    sm_config_set_sideset(&cfg, 1, false, false);
    sm_config_set_sideset_pins(&cfg, CLOCK_PIN);
    sm_config_set_clkdiv_int_frac8(&cfg, t->divider >> 8, t->divider & 255);
    sm_config_set_out_pins(&cfg, DATA_PIN, width);
    // Single uses separate MISO. Dual and Quad receive starting at QD0.
    sm_config_set_in_pins(&cfg, DATA_PIN + (width == 1 ? 1U : 0U));
    sm_config_set_out_shift(&cfg, false, !receive, 8);
    sm_config_set_in_shift(&cfg, false, receive, 8);
    pio_sm_init(data->pio, data->sm, program, &cfg);
    uint32_t outputs = receive ? 0 : (BIT(width) - 1) << DATA_PIN;
    pio_sm_set_pindirs_with_mask(data->pio, data->sm, outputs, DATA_MASK);
    pio_sm_put(data->pio, data->sm, (uint32_t)(bytes * (8 / width) - 1));
    pio_sm_set_enabled(data->pio, data->sm, true);
}

static int receive_word(struct transaction *t, uint32_t *word)
{
    struct bus_data *data = t->bus;
    while (pio_sm_is_rx_fifo_empty(data->pio, data->sm)) {
        if (k_uptime_get() >= t->deadline) return -ETIMEDOUT;
    }
    *word = pio_sm_get(data->pio, data->sm);
    return 0;
}

static int select_chip(void *ctx, bool active)
{
    struct transaction *t = ctx;
    struct bus_data *data = t->bus;
    if (!active) {
        pio_sm_set_enabled(data->pio, data->sm, false);
        pio_sm_set_pins_with_mask(data->pio, data->sm, 0, CLOCK_MASK);
        k_busy_wait(t->cs_delay);
    }
    int rc = gpio_pin_set_dt(&cs, active);
    if (active && rc == 0) k_busy_wait(t->cs_delay);
    if (!active) pio_sm_set_pindirs_with_mask(data->pio, data->sm, 0, DATA_MASK);
    return rc;
}

static int send_bytes(void *ctx, unsigned width, const uint8_t *bytes, size_t len)
{
    struct transaction *t = ctx;
    struct bus_data *data = t->bus;
    start_phase(t, width, len, false);
    for (size_t i = 0; i < len; ++i) {
        while (pio_sm_is_tx_fifo_full(data->pio, data->sm)) {
            if (k_uptime_get() >= t->deadline) return -ETIMEDOUT;
        }
        pio_sm_put(data->pio, data->sm, (uint32_t)bytes[i] << 24);
    }
    uint32_t done;
    return receive_word(t, &done);
}

static int read_bytes(void *ctx, unsigned width, uint8_t *bytes, size_t len)
{
    struct transaction *t = ctx;
    start_phase(t, width, len + 1, true);
    uint32_t value;
    int rc = receive_word(t, &value); // Dummy byte during bus turnaround.
    for (size_t i = 0; rc == 0 && i < len; ++i) {
        rc = receive_word(t, &value);
        if (rc == 0) bytes[i] = (uint8_t)value;
    }
    return rc == 0 ? receive_word(t, &value) : rc;
}

static int transceive(const struct device *dev, const struct spi_config *config,
                      const struct spi_buf_set *tx, const struct spi_buf_set *rx)
{
    if (config->operation != SPI_WORD_SET(8) ||
        !spi_cs_is_gpio(config) || !config->frequency ||
        config->cs.gpio.port != cs.port || config->cs.gpio.pin != cs.pin) return -ENOTSUP;

    /* Match the two buffer layouts of Zephyr v4.5.1 eth_w6300.c. */
    if (!tx || !tx->count || !tx->buffers || !tx->buffers[0].buf ||
        tx->buffers[0].len != W6300_HEADER_SIZE) return -EINVAL;

    const uint8_t *header = tx->buffers[0].buf;
    const uint8_t *payload_tx = NULL;
    uint8_t *payload_rx = NULL;
    size_t len;
    if (header[0] & W6300_WRITE_BIT) {
        if (rx || tx->count != 2 || !tx->buffers[1].buf) return -EINVAL;
        len = tx->buffers[1].len;
        payload_tx = tx->buffers[1].buf;
    } else {
        if (tx->count != 1 || !rx || !rx->buffers || rx->count != 2 ||
            rx->buffers[0].buf || rx->buffers[0].len != W6300_HEADER_SIZE ||
            !rx->buffers[1].buf) return -EINVAL;
        len = rx->buffers[1].len;
        payload_rx = rx->buffers[1].buf;
    }
    if (!len || len > UINT16_MAX) return -EINVAL;

    uint32_t rate;
    int rc = clock_control_get_rate(DEVICE_DT_GET(DT_CLOCKS_CTLR(BUS)),
                                    (clock_control_subsys_t)DT_CLOCKS_CELL(BUS, clk_id), &rate);
    if (rc < 0) return rc;
    const uint64_t divider = DIV_ROUND_UP((uint64_t)rate * 256, (uint64_t)config->frequency * 4);
    if (divider < 256 || divider >= (UINT32_C(65536) << 8)) return -ERANGE;

    struct bus_data *data = dev->data;
    k_mutex_lock(&data->mutex, K_FOREVER);
    struct transaction t = {
        .bus = data, .divider = (uint32_t)divider,
        .deadline = k_uptime_get() + 50 + DIV_ROUND_UP((len + 4) * 8000ULL, config->frequency),
        .cs_delay = MAX(1, config->cs.delay),
    };
    const struct w6300_bus_ops ops = {select_chip, send_bytes, read_bytes};
    rc = w6300_exchange(&ops, &t, LANES, header, payload_tx, payload_rx, len);
    k_mutex_unlock(&data->mutex);
    return rc;
}

static int release(const struct device *dev, const struct spi_config *config)
{
    ARG_UNUSED(dev);
    ARG_UNUSED(config);
    return -ENOTSUP;
}

static DEVICE_API(spi, api) = {.transceive = transceive, .release = release};
SPI_DEVICE_DT_DEFINE(BUS, init, NULL, &bus, NULL, POST_KERNEL, CONFIG_SPI_INIT_PRIORITY, &api);
