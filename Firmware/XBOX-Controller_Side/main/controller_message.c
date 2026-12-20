#include "controller_message.h"

#include <inttypes.h>
#include <stdio.h>

enum {
    BUTTON_LIST_BUFFER_SIZE_BYTES = 128
};

static const struct {
    const char *name;
    uint16_t mask;
} buttons[] = {
    {"A",      XBOX_BUTTON_A},
    {"B",      XBOX_BUTTON_B},
    {"X",      XBOX_BUTTON_X},
    {"Y",      XBOX_BUTTON_Y},
    {"Menu",   XBOX_BUTTON_MENU},
    {"View",   XBOX_BUTTON_VIEW},
    {"Up",     XBOX_BUTTON_DPAD_UP},
    {"Down",   XBOX_BUTTON_DPAD_DOWN},
    {"Left",   XBOX_BUTTON_DPAD_LEFT},
    {"Right",  XBOX_BUTTON_DPAD_RIGHT},
    {"LB",     XBOX_BUTTON_LB},
    {"RB",     XBOX_BUTTON_RB},
    {"LClick", XBOX_BUTTON_LEFT_STICK_CLICK},
    {"RClick", XBOX_BUTTON_RIGHT_STICK_CLICK}
};

int controller_message_format(char *message, size_t capacity, const xbox_report_t *report,
                              uint32_t session, uint32_t sequence)
{
    char pressed[BUTTON_LIST_BUFFER_SIZE_BYTES] = {0};
    size_t used = 0;

    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        if ((report->button_bits & buttons[i].mask) == 0) {
            continue;
        }

        int written = snprintf(
            pressed + used,
            sizeof(pressed) - used,
            "%s%s",
            used == 0 ? "" : ",",
            buttons[i].name
        );

        if (written < 0) {
            break;
        }

        if ((size_t)written >= sizeof(pressed) - used) {
            break;
        }

        used += (size_t)written;
    }

    int length = snprintf(
        message,
        capacity,
        "Report=%u | LT=%u RT=%u | L=(%d,%d) R=(%d,%d) | Buttons=%s\n",
        (unsigned)report->sequence,
        (unsigned)report->left_trigger,
        (unsigned)report->right_trigger,
        (int)report->left_x,
        (int)report->left_y,
        (int)report->right_x,
        (int)report->right_y,
        pressed[0] != '\0' ? pressed : "none"
    );

    if (length < 0 || (size_t)length >= capacity) {
        return CONTROLLER_MESSAGE_REPORT_ERROR;
    }

    const size_t remaining = capacity - (size_t)length;
    const int link_length = snprintf(
        message + length,
        remaining,
        "Link=%08" PRIx32 ":%08" PRIx32 "\n",
        session,
        sequence
    );
    if (link_length < 0 || (size_t)link_length >= remaining) {
        return CONTROLLER_MESSAGE_LINK_ERROR;
    }

    return length + link_length;
}
