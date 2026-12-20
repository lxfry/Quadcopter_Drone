#ifndef ESPNOW_TX_H
#define ESPNOW_TX_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

enum {
    ESPNOW_TX_MAC_SIZE_BYTES = 6
};

typedef struct {
    uint8_t channel;
    uint8_t receiver_mac[ESPNOW_TX_MAC_SIZE_BYTES];
    const char *frequency_band;
} espnow_tx_config_t;

espnow_tx_config_t espnow_tx_get_config(void);

void espnow_tx_init(void);

esp_err_t espnow_tx_send(const uint8_t *data, size_t length);

void espnow_tx_get_station_mac(uint8_t mac[ESPNOW_TX_MAC_SIZE_BYTES]);

#endif
