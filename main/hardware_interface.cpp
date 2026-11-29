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
#define HALF_BIT_US 500   

#define INTER_MSG_DELAY_ON_1_MS 284
#define INTER_MSG_DELAY_ON_2_MS 387 

#define INTER_MSG_DELAY_OFF_1_MS 11
#define INTER_MSG_DELAY_OFF_2_MS 277
#define INTER_MSG_DELAY_OFF_3_MS 689 


static const bool INVERT_MANCHESTER = false; 

static rmt_channel_handle_t tx_channel = NULL;
static rmt_encoder_handle_t copy_encoder = NULL;

// After the last data bit the original module behaves like this (see traces/On.sr, Off.sr):
//  - last bit 0 -> line is LOW after the bit; it stays LOW for ~1.5 ms more, then goes idle HIGH
//  - last bit 1 -> line is already HIGH (idle); nothing else is sent
#define FRAME_END_LOW_EXTRA_US 1500

void send_sequence(uint32_t data, uint8_t bit_len) {
    if (bit_len == 0 || bit_len > 32) return;
    
    rmt_symbol_word_t items[36]; 
    int symbol_idx = 0;
    
    // 1. SYNC-PULS (Break + MAB)
    items[symbol_idx].duration0 = 2050;
    items[symbol_idx].level0 = 1; 
    // MAB
    items[symbol_idx].duration1 = 500; 
    items[symbol_idx].level1 = 0; 
    
    symbol_idx++;

    // 2. STARTBIT (Manchester '0')

    items[symbol_idx].duration0 = HALF_BIT_US;
    items[symbol_idx].level0 = 0;
    
    items[symbol_idx].duration1 = HALF_BIT_US;
    items[symbol_idx].level1 = 1;
    
    symbol_idx++;

    // 3. DATA(LSB first)
    for (int i = 0; i < bit_len; i++) {
        bool bit = (data >> i) & 0x01;
        
        if (INVERT_MANCHESTER) bit = !bit;
        items[symbol_idx].duration0 = HALF_BIT_US;
        items[symbol_idx].level0 = bit ? 1 : 0; 
    
        items[symbol_idx].duration1 = HALF_BIT_US;
        items[symbol_idx].level1 = bit ? 0 : 1; 
        
        symbol_idx++;
    }

    // 4. FRAME END (depends on the last bit, see FRAME_END_LOW_EXTRA_US)
    //    level1 == 1 means the line is LOW (invert_out) -> hold it LOW a bit longer.
    //    Otherwise the line is already HIGH and simply stays idle after the transmission.
    if (items[symbol_idx - 1].level1 == 1) {
        items[symbol_idx - 1].duration1 += FRAME_END_LOW_EXTRA_US;
    }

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
                    // Original module sends 0x1D (8 bit) ~590 ms after power on.
                    // (0x47 is the same frame in Loriowar's inverted/MSB-first notation.)
                    ESP_LOGI(TAG_HW, "Sending INIT sequence (0x1D)...");
                    send_sequence(0x1D, 8);
                    break;

                case CMD_SEND_ON:
                    ESP_LOGI(TAG_HW, "Sending ON sequences...");
                    send_sequence(0x0117, 16);   // power: on
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_ON_1_MS));
                    send_sequence(0xFF23, 16);   // speed: 0xFF (full)
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_ON_2_MS));
                    send_sequence(0x0117, 16);   // power: on (repeat)
                    break;

                case CMD_SEND_OFF:
                    ESP_LOGI(TAG_HW, "Sending OFF sequences...");
                    send_sequence(0xAC17, 16);   // power: off
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_1_MS));
                    //send_sequence(0x000123, 24); // speed: ramp down?
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_2_MS));
                    send_sequence(0x00A0, 16);   // unknown
                    vTaskDelay(pdMS_TO_TICKS(INTER_MSG_DELAY_OFF_3_MS));
                    send_sequence(0x0023, 16);   // speed: 0x00
                    break;
                case  CMD_NO_SEND:
                break;
                
            }
        }
    }
}