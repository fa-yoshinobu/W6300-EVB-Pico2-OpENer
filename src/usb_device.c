/* Zephyr's CDC_ACM_SERIAL_INITIALIZE_AT_BOOT registers only the first port.
 * Port 0 carries the log and port 1 carries src/usb_io.c.
 */
#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/logging/log.h>
#include <zephyr/usb/usbd.h>

LOG_MODULE_REGISTER(usb_device, LOG_LEVEL_INF);

// Zephyr's sample VID/PID, for laboratory use only. gui/Link.cs looks for them.
USBD_DEVICE_DEFINE(usb, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), 0x2fe3, 0x0004);
USBD_DESC_LANG_DEFINE(language);
USBD_DESC_MANUFACTURER_DEFINE(manufacturer, "Zephyr Project");
USBD_DESC_PRODUCT_DEFINE(product, "W6300 OpENer");
USBD_DESC_SERIAL_NUMBER_DEFINE(serial_number);
USBD_DESC_CONFIG_DEFINE(description, "FS Configuration");
USBD_CONFIGURATION_DEFINE(configuration, 0, 125, &description);

static int usb_start(void) {
    int rc = usbd_add_descriptor(&usb, &language);
    if (!rc) rc = usbd_add_descriptor(&usb, &manufacturer);
    if (!rc) rc = usbd_add_descriptor(&usb, &product);
    if (!rc) rc = usbd_add_descriptor(&usb, &serial_number);
    if (!rc) rc = usbd_add_configuration(&usb, USBD_SPEED_FS, &configuration);
    if (!rc) rc = usbd_register_all_classes(&usb, USBD_SPEED_FS, 1, NULL);
    if (!rc) rc = usbd_device_set_code_triple(&usb, USBD_SPEED_FS, USB_BCC_MISCELLANEOUS, 0x02, 0x01);
    if (!rc) rc = usbd_init(&usb);
    if (!rc) rc = usbd_enable(&usb);
    if (rc) LOG_ERR("USB start failed: %d", rc);
    return rc;
}
SYS_INIT(usb_start, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
