#include "espnow_tx.h"

#include <string.h>

#include "esp_event.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#define ESPNOW_CHANNEL 1

static const uint8_t receiver_mac[ESPNOW_TX_MAC_SIZE_BYTES] = {
    0xE8, 0xF6, 0x0A, 0xA8, 0xD5, 0x68
};

espnow_tx_config_t espnow_tx_get_config(void)
{
    espnow_tx_config_t config = {
        .channel = ESPNOW_CHANNEL,
        .frequency_band = "2.4 GHz",
    };
    memcpy(config.receiver_mac, receiver_mac, sizeof(config.receiver_mac));
    return config;
}

void espnow_tx_init(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());

    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));

    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_now_init());

    esp_now_peer_info_t peer = {0};

    memcpy(peer.peer_addr, receiver_mac, sizeof(receiver_mac));
    peer.channel = ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;

    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
}

esp_err_t espnow_tx_send(const uint8_t *data, size_t length)
{
    return esp_now_send(receiver_mac, data, length);
}

void espnow_tx_get_station_mac(uint8_t mac[ESPNOW_TX_MAC_SIZE_BYTES])
{
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
}
