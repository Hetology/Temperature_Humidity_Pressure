#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "bme280.h"
#include "esp_log.h"

static const char* TAG = "APP";
#define I2C_SDA GPIO_NUM_8
#define I2C_SCL GPIO_NUM_9
#define I2C_PORT I2C_NUM_0



void app_main(void)
{
    // 1) Tạo I2C bus
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .flags.enable_internal_pullup = true, // bật pull-up nội, vẫn nên có pull-up module/ngoài
    };

    i2c_master_bus_handle_t bus = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));

    // 2) Init BME280 với addr=0 => auto detect 0x76/0x77 bằng chip id
    bme280_t bme;
    esp_err_t err = bme280_init(&bme, bus, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BME280 init failed: %s", esp_err_to_name(err));
        ESP_LOGE(TAG, "Check wiring (3V3/GND/SDA/SCL), pullups, or address.");
        while (1) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    ESP_LOGI(TAG, "BME280 detected at I2C address 0x%02X", bme.addr);

    // 3) Configure (MVP)
    bme280_cfg_t cfg = {
        .osrs_t = 1, .osrs_p = 1, .osrs_h = 1, // x1
        .mode = 3,                              // normal
        .filter = 0,
        .standby = 0
    };
    ESP_ERROR_CHECK(bme280_configure(&bme, &cfg));

    // 4) Loop read
    while (1) {
        float t, h, p;
        if (bme280_read(&bme, &t, &h, &p) == ESP_OK) {
            ESP_LOGI(TAG, "T=%.2f C | H=%.2f %%RH | P=%.0f Pa", t, h, p);
        }
        else {
            ESP_LOGW(TAG, "Read failed");
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
