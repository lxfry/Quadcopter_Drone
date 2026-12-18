#include "receiver_runtime.h"

#include <stdint.h>
#include <stdio.h>

#include "esp_mac.h"

static const uint8_t transmitter_mac[6] = {0xE8, 0xF6, 0x0A, 0xA8, 0x9C, 0xF8};

static void print_startup(const uint8_t mac[6])
{
    printf("Combined CRSF controller bench diagnostic, station MAC " MACSTR ", transmitter " MACSTR "\n",
           MAC2STR(mac), MAC2STR(transmitter_mac));
    puts("Isolated bench only. Disconnect propulsion power and keep AUX1 unassigned in Betaflight.");
    puts("AETR: LX=roll LY=pitch RX=yaw. Supervised RT=throttle. LB+RB request=AUX1.");
    puts("A drives GPIO47 buzzer. USB input freshness is unverified.");
}

void app_main(void)
{
    receiver_run(transmitter_mac, receiver_encode_bench, print_startup, NULL);
}
