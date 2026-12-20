#ifndef XBOX_USB_H
#define XBOX_USB_H

#include <stdbool.h>
#include <stdint.h>

#include "xbox_report.h"

typedef void (*xbox_usb_report_callback_t)(const xbox_report_t *report,
                                           uint32_t session, uint32_t sequence);

typedef struct {
    const char *controller_name;
    uint16_t vendor_id;
    uint16_t product_id;
    unsigned nominal_update_rate_hz;
    unsigned supervision_deadline_ms;
} xbox_usb_config_t;

xbox_usb_config_t xbox_usb_get_config(void);

bool xbox_usb_start(xbox_usb_report_callback_t callback);

#endif
