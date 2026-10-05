#include "state_machine.hpp"
#include "app_types.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG_CTRL = "STATE_MACHINE";

void turn_vacuum_on() {
    HwCommand cmd = CMD_SEND_ON;
    if (xQueueSend(hw_queue, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE("HARDWARE", "Failed to send Vacuum ON command to queue!");
    } else {
        ESP_LOGI("HARDWARE", "Vacuum ON command sent.");
    }
}

void turn_vacuum_off() {
    HwCommand cmd = CMD_SEND_OFF;
    if (xQueueSend(hw_queue, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE("HARDWARE", "Failed to send Vacuum OFF command to queue!");
    } else {
        ESP_LOGI("HARDWARE", "Vacuum OFF command sent.");
    }
}

void toggle_vacuum_state(VacuumState& current_state) {
    if (current_state == VacuumState::STATE_ON) {
        turn_vacuum_off();
        current_state = VacuumState::STATE_OFF;
    } else {
        turn_vacuum_on();
        current_state = VacuumState::STATE_ON;
    }
}


void task_state_machine(void *pvParameters)
{
    VacuumState current_state = STATE_STARTUP_DELAY;
    HwCommand cmd;

    ESP_LOGI(TAG_CTRL, "Starting 590ms boot sequence...");
    vTaskDelay(pdMS_TO_TICKS(590));

    cmd = CMD_SEND_INIT;
    xQueueSend(hw_queue, &cmd, pdMS_TO_TICKS(100));

    current_state = STATE_OFF;
    ESP_LOGW(TAG_CTRL, "Boot sequence complete. Vacuum is READY (State: OFF).");

    CtrlEvent incoming_event;
    while (1)
    {
        if (xQueueReceive(ctrl_queue, &incoming_event, portMAX_DELAY) == pdTRUE)
        {
            switch (incoming_event)
            {
            case EV_TOOL_ON:
                ESP_LOGI("VACUUM", "Tool ON received -> Turning Vacuum ON");
                turn_vacuum_on();
                current_state = VacuumState::STATE_ON;
                break;

            case EV_TOOL_OFF:
                ESP_LOGI("VACUUM", "Tool OFF received -> Turning Vacuum OFF");
                turn_vacuum_off();
                current_state = VacuumState::STATE_OFF;
                break;

            case EV_CLICK_SINGLE:
                ESP_LOGI("VACUUM", "Tool OFF received -> Turning Vacuum OFF");
                toggle_vacuum_state(current_state);
                break;

            default:
                ESP_LOGI("VACUUM", "Unused Event, skipping");
                break;
            }
        }
    }
}