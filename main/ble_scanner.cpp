#include "ble_scanner.hpp"
#include "app_types.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

static const char *TAG_BLE = "BLE_SCANNER";

static const char *BLE_MAC_SHELLY_BTN = "F8:44:77:42:ef:88";
static const char *BLE_MAC_MAKITA_BAT = "10:00:3b:b1:3b:e2";

static const char *TARGET_MACS[] = {
    BLE_MAC_SHELLY_BTN, // Shelly Button
    BLE_MAC_MAKITA_BAT  // Makita Battery Sensor
};
static const int TARGET_MACS_COUNT = sizeof(TARGET_MACS) / sizeof(TARGET_MACS[0]);

static uint32_t last_detection_time = 0;
static const uint32_t BURST_COOLDOWN_MS = 2500;

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_DISC)
    {
        char addr_str[18];
        sprintf(addr_str, "%02x:%02x:%02x:%02x:%02x:%02x",
                event->disc.addr.val[5], event->disc.addr.val[4], event->disc.addr.val[3],
                event->disc.addr.val[2], event->disc.addr.val[1], event->disc.addr.val[0]);

        // 1. MAC Filter, just use hardcoded BLE-MACs ignore all other
        bool is_target = false;
        for (int m = 0; m < TARGET_MACS_COUNT; m++)
        {
            if (strcasecmp(addr_str, TARGET_MACS[m]) == 0)
            {
                is_target = true;
                break;
            }
        }

        if (is_target)
        {
            uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
            // ESP_LOGI(TAG_BLE, "Found a Target MAC %s", addr_str);

            // Cooldown
            if ((current_time - last_detection_time) > BURST_COOLDOWN_MS || last_detection_time == 0)
            {

                CtrlEvent event_to_send = EV_PLAIN_ADV_EVENT;
                bool parsed_successfully = false;

                const uint8_t *data = event->disc.data;
                int len = event->disc.length_data;
                int i = 0;
                // process the advertising data
                while (i < len)
                {
                    uint8_t ad_len = data[i];
                    if (ad_len == 0 || i + ad_len >= len)
                        break;

                    uint8_t ad_type = data[i + 1];

                    if (ad_type == 0x16 && ad_len >= 4)
                    {
                        uint16_t uuid = data[i + 2] | (data[i + 3] << 8);

                        // accept little and big endian uuid
                        if (uuid == 0xD2FC || uuid == 0xFCD2)
                        {
                            int bthome_len = ad_len - 3;
                            const uint8_t *bthome_data = &data[i + 4];

                            char hex_dump[64] = {0};
                            int offset = 0;
                            for (int d = 0; d < bthome_len && d < 20; d++)
                            {
                                offset += sprintf(hex_dump + offset, "%02X ", bthome_data[d]);
                            }
                            ESP_LOGI(TAG_BLE, "-> BTHome Paket von %s | Hex: [%s]", addr_str, hex_dump);

                            uint8_t device_info = bthome_data[0];
                            if (device_info & 0x01)
                            {
                                ESP_LOGW(TAG_BLE, "Payload is encrypted! Cannot parse.");
                                break;
                            }

                            int j = 1;
                            while (j < bthome_len)
                            {
                                uint8_t obj_id = bthome_data[j];

                                if (obj_id == 0x00 && j + 1 < bthome_len)
                                {
                                    j += 2;
                                }
                                else if (obj_id == 0x01 && j + 1 < bthome_len)
                                {
                                    j += 2;
                                }

                                else if (obj_id == 0x3A && j + 1 < bthome_len)
                                {
                                    if (strcasecmp(addr_str, BLE_MAC_MAKITA_BAT) == 0)
                                    {
                                        uint8_t val = bthome_data[j + 1];
                                        if (val == 1)
                                        {
                                            event_to_send = EV_TOOL_ON;
                                            ESP_LOGI(TAG_BLE, "Parsed: Makita TOOL ON");
                                        }
                                        else
                                        {
                                            event_to_send = EV_TOOL_OFF;
                                            ESP_LOGI(TAG_BLE, "Parsed: Makita TOOL OFF");
                                        }
                                    }
                                    else if (strcasecmp(addr_str, BLE_MAC_SHELLY_BTN) == 0)
                                    {
                                        uint8_t click_val = bthome_data[j + 1];
                                        if (click_val == 1)
                                        {
                                            event_to_send = EV_CLICK_SINGLE;
                                            ESP_LOGI(TAG_BLE, "Parsed: Shelly SINGLE CLICK");
                                        }
                                        else if (click_val == 2)
                                        {
                                            event_to_send = EV_CLICK_DOUBLE;
                                            ESP_LOGI(TAG_BLE, "Parsed: Shelly DOUBLE CLICK");
                                        }
                                        else if (click_val == 3)
                                        {
                                            event_to_send = EV_CLICK_TRIPLE;
                                            ESP_LOGI(TAG_BLE, "Parsed: Shelly TRIPLE CLICK");
                                        }
                                        else if (click_val == 4)
                                        {
                                            event_to_send = EV_CLICK_LONG;
                                            ESP_LOGI(TAG_BLE, "Parsed: Shelly LONG PRESS");
                                        }
                                    }
                                    else
                                    {
                                        ESP_LOGW(TAG_BLE, "Unknown BLE MAC");
                                        break;
                                    }
                                    parsed_successfully = true;
                                    j += 2;
                                    break;
                                }
                                // Unknown Object IDs
                                else
                                {
                                    j++;
                                }
                            }
                            break;
                        }
                    }
                    i += ad_len + 1;
                }

                if (parsed_successfully)
                {
                    last_detection_time = current_time;
                    if (xQueueSend(ctrl_queue, &event_to_send, 0) != pdTRUE)
                    {
                        ESP_LOGE(TAG_BLE, "Controller queue full! Event dropped.");
                    }
                }
            }
        }
    }
    return 0;
}

void ble_host_task(void *param)
{
    ESP_LOGI(TAG_BLE, "BLE Host Task started.");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void start_ble_scan()
{
    struct ble_gap_disc_params disc_params;
    memset(&disc_params, 0, sizeof(disc_params));
    disc_params.passive = 1;
    disc_params.filter_duplicates = 0;

    ble_gap_disc(BLE_OWN_ADDR_PUBLIC, BLE_HS_FOREVER, &disc_params, ble_gap_event_cb, NULL);
    ESP_LOGI(TAG_BLE, "Scanner running...");
}

void init_ble_scanner()
{
    nimble_port_init();
    ble_hs_cfg.sync_cb = start_ble_scan;
    nimble_port_freertos_init(ble_host_task);
}