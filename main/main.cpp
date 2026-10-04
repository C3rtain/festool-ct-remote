#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"

#include "app_types.hpp"
#include "state_machine.hpp"
#include "hardware_interface.hpp"
#include "ble_scanner.hpp"

QueueHandle_t ctrl_queue;
QueueHandle_t hw_queue;

extern "C" void app_main(void) {
    // 1. Initialize NVS (required for NimBLE)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Create queues
    ctrl_queue = xQueueCreate(10, sizeof(CtrlEvent));
    hw_queue   = xQueueCreate(10, sizeof(HwCommand));

    // 3. Start FreeRTOS Tasks
    xTaskCreate(task_state_machine, "Task_State_Machine", 4096, NULL, 5, NULL);
    xTaskCreate(task_hardware,      "Task_Hardware",      4096, NULL, 6, NULL);

    // 4. Initialize BLE Scanner
    init_ble_scanner();
}