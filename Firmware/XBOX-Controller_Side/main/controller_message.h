#ifndef CONTROLLER_MESSAGE_H
#define CONTROLLER_MESSAGE_H

#include <stddef.h>
#include <stdint.h>

#include "xbox_report.h"

enum {
    CONTROLLER_MESSAGE_REPORT_ERROR = -1,
    CONTROLLER_MESSAGE_LINK_ERROR = -2
};

int controller_message_format(char *message, size_t capacity, const xbox_report_t *report,
                              uint32_t session, uint32_t sequence);

#endif
