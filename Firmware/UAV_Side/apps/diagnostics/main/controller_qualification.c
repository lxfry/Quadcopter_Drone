#include "receiver_runtime.h"

#include <inttypes.h>
#include <stdio.h>

#include "esp_err.h"
#include "esp_mac.h"

static void print_startup(const uint8_t mac[6])
{
    puts("Xbox receiver qualification. Physically disconnect propulsion power.");
    puts("Actual throttle and all AUX channels are fixed low. RT and simulated arm are logged on UART0.");
    puts("Report observations measure received bytes. Controller-input validity is unverified.");
    printf("Station MAC " MACSTR ", transmitter %s\n", MAC2STR(mac), UAV_XBOX_TX_MAC);
    puts("LX=roll LY=pitch RX=yaw. A drives GPIO47 buzzer.");
}

static void log_qualification(const controller_link_sample_t *sample, const receiver_output_t *output)
{
    static const char *const observations[] = {
        [CONTROLLER_REPORT_BASELINE] = "baseline",
        [CONTROLLER_REPORT_REPEATED] = "repeated",
        [CONTROLLER_REPORT_CHANGED] = "changed",
    };
    const controller_input_t *input = &sample->input;
    printf("arrival_us=%" PRId64 " Link=%08" PRIx32 ":%08" PRIx32 " Report=%u %s observed_age_us=%" PRId64
           " RT=%u simulated_RT=%u simulated_arm=%u\n",
           sample->received_us, input->link_session, input->link_sequence, (unsigned int)input->usb_report_sequence,
           observations[sample->report_observation], sample->received_us - sample->report_first_seen_us,
           (unsigned int)input->rt, (unsigned int)output->supervised_rt, (unsigned int)output->arm_requested);
}

static void report_cycle(int64_t now_us, bool frame_ready, const controller_link_sample_t *sample,
                         const receiver_output_t *output)
{
    static bool had_frame;
    if (sample != NULL) {
        log_qualification(sample, output);
    } else if (had_frame && !frame_ready) {
        printf("time_us=%" PRId64 " accepted radio data expired; CRSF and buzzer stopped\n", now_us);
    }
    had_frame = frame_ready;
}

void app_main(void)
{
    uint8_t transmitter_mac[6];
    const int mac_parts = sscanf(UAV_XBOX_TX_MAC, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx",
                                 &transmitter_mac[0], &transmitter_mac[1], &transmitter_mac[2],
                                 &transmitter_mac[3], &transmitter_mac[4], &transmitter_mac[5]);
    ESP_ERROR_CHECK(mac_parts == 6 ? ESP_OK : ESP_ERR_INVALID_MAC);
    receiver_run(transmitter_mac, receiver_encode_qualification, print_startup, report_cycle);
}
