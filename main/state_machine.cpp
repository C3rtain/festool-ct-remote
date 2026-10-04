#include "state_machine.hpp"
#include "app_types.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG_CTRL = "STATE_MACHINE";

void task_state_machine(void *pvParameters) {
    VacuumState current_state = STATE_STARTUP_DELAY;
    HwCommand cmd;

    ESP_LOGI(TAG_CTRL, "Starting 590ms boot sequence...");
    vTaskDelay(pdMS_TO_TICKS(590)); 
    
    cmd = CMD_SEND_INIT;
    xQueueSend(hw_queue, &cmd, pdMS_TO_TICKS(100)); 
    
    current_state = STATE_OFF;
    ESP_LOGW(TAG_CTRL, "Boot sequence complete. Vacuum is READY (State: OFF).");

    CtrlEvent incoming_event;
    while (1) {
        if (xQueueReceive(ctrl_queue, &incoming_event, portMAX_DELAY)) {
            // Toggle Logic (Single Click or Fallback)
            if (incoming_event == EV_CLICK_SINGLE || incoming_event == EV_PLAIN_ADV_EVENT || incoming_event == EV_CLICK_DOUBLE ) {
                
                if (current_state == STATE_OFF) {
                    ESP_LOGW(TAG_CTRL, "State logically changed: OFF -> ON");
                    current_state = STATE_ON;
                } else {
                    ESP_LOGW(TAG_CTRL, "State logically changed: ON -> OFF");
                    current_state = STATE_OFF;
                }
                
                if (current_state == STATE_OFF)
                {
                    cmd = CMD_SEND_OFF;
                }
                else if (current_state == STATE_ON)
                {
                    cmd = CMD_SEND_ON;
                }
                else 
                { 
                    cmd = CMD_NO_SEND;
                }
                if (cmd != CMD_NO_SEND)
                {
                    xQueueSend(hw_queue, &cmd, pdMS_TO_TICKS(100));
                }
            } 
            // Long/Triple Press can be mapped here later
            else if (incoming_event == EV_CLICK_LONG) {
                ESP_LOGW(TAG_CTRL, "Long press ignored for now.");
            }
        }
    }
}