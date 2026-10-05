#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

enum VacuumState {
    STATE_STARTUP_DELAY,
    STATE_OFF,
    STATE_ON,
    STATE_UNKNOWN
};

enum CtrlEvent {
    EV_CLICK_SINGLE,
    EV_CLICK_DOUBLE,
    EV_CLICK_TRIPLE,
    EV_CLICK_LONG,
    EV_PLAIN_ADV_EVENT,
    EV_TOOL_ON,
    EV_TOOL_OFF
};

enum HwCommand {
    CMD_SEND_INIT,
    CMD_SEND_ON,
    CMD_SEND_OFF,
    CMD_NO_SEND
};

extern QueueHandle_t ctrl_queue;
extern QueueHandle_t hw_queue;