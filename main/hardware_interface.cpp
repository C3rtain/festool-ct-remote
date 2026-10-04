#include "hardware_interface.hpp"
#include "app_types.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/rmt_tx.h"
#include "hal/rmt_types.h"
#include <string.h>

static const char* TAG_HW = "HARDWARE";

// --- CONFIGURATION ---
#define FESTOOL_TX_PIN 4
#define HALF_BIT_US 500       // Timing beibehalten
// ANGEPASST: 250ms Delay + ~8ms Sendezeit = ~258ms Gesamtpause (wie bei tjob)
#define INTER_MSG_DELAY_ON_1_MS 284
#define INTER_MSG_DELAY_ON_2_MS 387 

#define INTER_MSG_DELAY_OFF_1_MS 11
#define INTER_MSG_DELAY_OFF_2_MS 277
#define INTER_MSG_DELAY_OFF_3_MS 689 


// Auf false belassen, da wir die Invertierung nun direkt über die RMT-Hardware (siehe unten) machen
static const bool INVERT_MANCHESTER = false; 

static rmt_channel_handle_t tx_channel = NULL;
static rmt_encoder_handle_t copy_encoder = NULL;

void send_sequence(uint32_t data, uint8_t bit_len) {
    if (bit_len > 30) return; 
    
    rmt_symbol_word_t items[36]; 
    int symbol_idx = 0;
    
    // 1. SYNC-PULS (Break + MAB)
    // Kabel: 2050 µs LOW, dann nur 500 µs HIGH (verschmilzt mit dem Startbit!)
    // Code invertiert: 1 dann 0
    items[symbol_idx].duration0 = 2050;
    items[symbol_idx].level0 = 1; 
    
    items[symbol_idx].duration1 = 500; // GEÄNDERT: MAB ist nur 500 µs lang
    items[symbol_idx].level1 = 0; 
    
    symbol_idx++;

    // 2. STARTBIT (Manchester '0')
    // Kabel: HIGH dann LOW (erste Hälfte addiert sich zum MAB auf 1000 µs HIGH)
    // Code invertiert: 0 dann 1
    items[symbol_idx].duration0 = HALF_BIT_US;
    items[symbol_idx].level0 = 0;
    
    items[symbol_idx].duration1 = HALF_BIT_US;
    items[symbol_idx].level1 = 1;
    
    symbol_idx++;

    // 3. DATENBITS (LSB first)
    for (int i = 0; i < bit_len; i++) {
        bool bit = (data >> i) & 0x01;
        
        if (INVERT_MANCHESTER) bit = !bit;
        
        // Kabel '1' -> LOW dann HIGH (Code: 1 dann 0)
        // Kabel '0' -> HIGH dann LOW (Code: 0 dann 1)
        items[symbol_idx].duration0 = HALF_BIT_US;
        items[symbol_idx].level0 = bit ? 1 : 0; 
        
        items[symbol_idx].duration1 = HALF_BIT_US;
        items[symbol_idx].level1 = bit ? 0 : 1; 
        
        symbol_idx++;
    }

    // 4. STOP-SEQUENZ (End-of-Frame)
    // Kabel: 2050 µs LOW, danach Idle (HIGH)
    // Code invertiert: 1 dann 0
    items[symbol_idx].duration0 = 2050;
    items[symbol_idx].level0 = 1; 
    
    items[symbol_idx].duration1 = 1000; 
    items[symbol_idx].level1 = 0; 
    
    symbol_idx++;

    rmt_transmit_config_t tx_config = {};
    
    ESP_ERROR_CHECK(rmt_transmit(tx_channel, copy_encoder, items, symbol_idx * sizeof(rmt_symbol_word_t), &tx_config));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(tx_channel, -1));
}
void task_hardware(void *pvParameters) {
    // 1. RMT Initialization (ESP-IDF v5+)
    rmt_tx_channel_config_t tx_chan_config = {};
    tx_chan_config.gpio_num = (gpio_num_t)FESTOOL_TX_PIN;
    tx_chan_config.clk_src = RMT_CLK_SRC_DEFAULT;
    tx_chan_config.resolution_hz = 1000000; // 1MHz -> 1 Tick = 1 microsecond
    tx_chan_config.mem_block_symbols = 64;
    tx_chan_config.trans_queue_depth = 4;
    
    // NEU: Hardware-Invertierung aktivieren! 
    // Dadurch wird das Signal im Ruhemodus auf HIGH (Pull-Up) gezogen 
    // und die gesendeten Pegel werden spiegelverkehrt (genau wie bei tjob) ausgegeben.
    tx_chan_config.flags.invert_out = 1; 

    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_chan_config, &tx_channel));

    rmt_copy_encoder_config_t copy_enc_config = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&copy_enc_config, &copy_encoder));
    ESP_ERROR_CHECK(rmt_enable(tx_channel));

    ESP_LOGI(TAG_HW, "RMT Transmitter initialized on GPIO %d.", FESTOOL_TX_PIN);

    HwCommand incoming_cmd;
    while (1) {
        if (xQueueReceive(hw_queue, &incoming_cmd, portMAX_DELAY)) {
            switch (incoming_cmd) {
                case CMD_SEND_INIT:
                    ESP_LOGI(TAG_HW, "Sending INIT sequence (47)...");
                    send_sequence(0x47, 7);
                    break;
                    
                case CMD_SEND_ON:
                    ESP_LOGI(TAG_HW, "Sending ON sequences...");
                    send_sequence(0x0117, 16);
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_ON_1_MS));
                    send_sequence(0xFF23, 16);
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_ON_2_MS));
                    send_sequence(0x0117, 16);
                    break;
                    
                case CMD_SEND_OFF:
                    ESP_LOGI(TAG_HW, "Sending OFF sequences...");
                    send_sequence(0xAC17, 16);
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_1_MS));
                    send_sequence(0x000123, 24);
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_2_MS));
                    send_sequence(0x00A, 16);
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_3_MS));
                    send_sequence(0x0023, 16);
                    break;
                case  CMD_NO_SEND:
                break;
                
            }
        }
    }
}