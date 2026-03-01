#include "bme280.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BME280_REG_ID        0xD0
#define BME280_REG_RESET     0xE0
#define BME280_REG_CTRL_HUM  0xF2
#define BME280_REG_STATUS    0xF3
#define BME280_REG_CTRL_MEAS 0xF4
#define BME280_REG_CONFIG    0xF5
#define BME280_REG_DATA      0xF7

#define BME280_CHIP_ID       0x60
#define BME280_RESET_VAL     0xB6

static esp_err_t rd(bme280_t* dev, uint8_t reg, uint8_t* buf, size_t len)
{
    return i2c_master_transmit_receive(dev->i2c_dev, &reg, 1, buf, len, 1000);
}

static esp_err_t wr8(bme280_t* dev, uint8_t reg, uint8_t val)
{
    uint8_t b[2] = { reg, val };
    return i2c_master_transmit(dev->i2c_dev, b, sizeof(b), 1000);
}

static int16_t sign_extend_12(int16_t v)
{
    // 12-bit signed in int16
    if (v & 0x0800) v |= 0xF000;
    return v;
}

static esp_err_t read_chip_id(i2c_master_bus_handle_t bus, uint8_t addr, uint8_t* out_id, i2c_master_dev_handle_t* out_dev)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000
    };

    i2c_master_dev_handle_t dev = NULL;
    esp_err_t err = i2c_master_bus_add_device(bus, &cfg, &dev);
    if (err != ESP_OK) return err;

    uint8_t reg = BME280_REG_ID;
    uint8_t id = 0;
    err = i2c_master_transmit_receive(dev, &reg, 1, &id, 1, 200);

    if (err == ESP_OK) {
        *out_id = id;
        *out_dev = dev;
        return ESP_OK;
    }

    i2c_master_bus_rm_device(dev);
    return err;
}

static esp_err_t read_calib(bme280_t* dev)
{
    uint8_t b1[26];
    ESP_ERROR_CHECK(rd(dev, 0x88, b1, sizeof(b1)));

    dev->dig_T1 = (uint16_t)(b1[1] << 8 | b1[0]);
    dev->dig_T2 = (int16_t)(b1[3] << 8 | b1[2]);
    dev->dig_T3 = (int16_t)(b1[5] << 8 | b1[4]);

    dev->dig_P1 = (uint16_t)(b1[7] << 8 | b1[6]);
    dev->dig_P2 = (int16_t)(b1[9] << 8 | b1[8]);
    dev->dig_P3 = (int16_t)(b1[11] << 8 | b1[10]);
    dev->dig_P4 = (int16_t)(b1[13] << 8 | b1[12]);
    dev->dig_P5 = (int16_t)(b1[15] << 8 | b1[14]);
    dev->dig_P6 = (int16_t)(b1[17] << 8 | b1[16]);
    dev->dig_P7 = (int16_t)(b1[19] << 8 | b1[18]);
    dev->dig_P8 = (int16_t)(b1[21] << 8 | b1[20]);
    dev->dig_P9 = (int16_t)(b1[23] << 8 | b1[22]);

    dev->dig_H1 = b1[25]; // register 0xA1

    uint8_t b2[7];
    ESP_ERROR_CHECK(rd(dev, 0xE1, b2, sizeof(b2)));

    dev->dig_H2 = (int16_t)(b2[1] << 8 | b2[0]);
    dev->dig_H3 = b2[2];

    // H4/H5 packed in E4/E5/E6
    int16_t h4 = (int16_t)((b2[3] << 4) | (b2[4] & 0x0F));
    int16_t h5 = (int16_t)((b2[5] << 4) | (b2[4] >> 4));
    dev->dig_H4 = sign_extend_12(h4);
    dev->dig_H5 = sign_extend_12(h5);

    dev->dig_H6 = (int8_t)b2[6];

    return ESP_OK;
}

esp_err_t bme280_init(bme280_t* dev, i2c_master_bus_handle_t bus, uint8_t addr)
{
    memset(dev, 0, sizeof(*dev));

    // Auto-detect address if addr==0
    uint8_t candidates[2] = { 0x76, 0x77 };
    i2c_master_dev_handle_t picked = NULL;
    uint8_t picked_addr = 0;
    uint8_t id = 0;

    if (addr != 0) {
        // direct
        esp_err_t err = read_chip_id(bus, addr, &id, &picked);
        if (err != ESP_OK) return err;
        if (id != BME280_CHIP_ID) {
            i2c_master_bus_rm_device(picked);
            return ESP_ERR_INVALID_RESPONSE;
        }
        picked_addr = addr;
    }
    else {
        // try 0x76 then 0x77
        for (int i = 0; i < 2; i++) {
            esp_err_t err = read_chip_id(bus, candidates[i], &id, &picked);
            if (err == ESP_OK && id == BME280_CHIP_ID) {
                picked_addr = candidates[i];
                break;
            }
            if (picked) {
                i2c_master_bus_rm_device(picked);
                picked = NULL;
            }
        }
        if (!picked) return ESP_ERR_NOT_FOUND;
    }

    dev->i2c_dev = picked;
    dev->addr = picked_addr;

    // reset
    ESP_ERROR_CHECK(wr8(dev, BME280_REG_RESET, BME280_RESET_VAL));
    vTaskDelay(pdMS_TO_TICKS(10));

    // wait NVM copy done (status bit0)
    for (int i = 0; i < 100; i++) {
        uint8_t st = 0;
        ESP_ERROR_CHECK(rd(dev, BME280_REG_STATUS, &st, 1));
        if ((st & 0x01) == 0) break;
        vTaskDelay(pdMS_TO_TICKS(2));
    }

    ESP_ERROR_CHECK(read_calib(dev));
    return ESP_OK;
}

esp_err_t bme280_configure(bme280_t* dev, const bme280_cfg_t* cfg)
{
    // config: t_sb (7..5), filter (4..2)
    uint8_t reg_config = (uint8_t)((cfg->standby & 0x07) << 5) |
        (uint8_t)((cfg->filter & 0x07) << 2);

    // ctrl_hum: osrs_h (2..0)
    uint8_t reg_ctrl_hum = (uint8_t)(cfg->osrs_h & 0x07);

    // ctrl_meas: osrs_t (7..5), osrs_p (4..2), mode (1..0)
    uint8_t reg_ctrl_meas = (uint8_t)((cfg->osrs_t & 0x07) << 5) |
        (uint8_t)((cfg->osrs_p & 0x07) << 2) |
        (uint8_t)(cfg->mode & 0x03);

    // NOTE: datasheet yêu cầu ghi CTRL_HUM trước rồi ghi CTRL_MEAS để latch OSRS_H
    ESP_ERROR_CHECK(wr8(dev, BME280_REG_CONFIG, reg_config));
    ESP_ERROR_CHECK(wr8(dev, BME280_REG_CTRL_HUM, reg_ctrl_hum));
    ESP_ERROR_CHECK(wr8(dev, BME280_REG_CTRL_MEAS, reg_ctrl_meas));

    return ESP_OK;
}

static int32_t compensate_T(bme280_t* dev, int32_t adc_T)
{
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)dev->dig_T1 << 1))) * ((int32_t)dev->dig_T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)dev->dig_T1)) * ((adc_T >> 4) - ((int32_t)dev->dig_T1))) >> 12) *
        ((int32_t)dev->dig_T3)) >> 14;
    dev->t_fine = var1 + var2;
    return (dev->t_fine * 5 + 128) >> 8; // temperature in 0.01 °C
}

static uint32_t compensate_P(bme280_t* dev, int32_t adc_P)
{
    int64_t var1 = (int64_t)dev->t_fine - 128000;
    int64_t var2 = var1 * var1 * (int64_t)dev->dig_P6;
    var2 = var2 + ((var1 * (int64_t)dev->dig_P5) << 17);
    var2 = var2 + (((int64_t)dev->dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)dev->dig_P3) >> 8) + ((var1 * (int64_t)dev->dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1) * (int64_t)dev->dig_P1) >> 33;
    if (var1 == 0) return 0;

    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = ((int64_t)dev->dig_P9 * (p >> 13) * (p >> 13)) >> 25;
    var2 = ((int64_t)dev->dig_P8 * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)dev->dig_P7) << 4);

    return (uint32_t)(p / 256); // Pa
}

static uint32_t compensate_H(bme280_t* dev, int32_t adc_H)
{
    int32_t v_x1 = dev->t_fine - 76800;
    v_x1 = (((((adc_H << 14) - ((int32_t)dev->dig_H4 << 20) - ((int32_t)dev->dig_H5 * v_x1)) + 16384) >> 15) *
        (((((((v_x1 * (int32_t)dev->dig_H6) >> 10) * (((v_x1 * (int32_t)dev->dig_H3) >> 11) + 32768)) >> 10) + 2097152) *
            (int32_t)dev->dig_H2 + 8192) >> 14));
    v_x1 = v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * (int32_t)dev->dig_H1) >> 4);
    v_x1 = (v_x1 < 0) ? 0 : v_x1;
    v_x1 = (v_x1 > 419430400) ? 419430400 : v_x1;
    return (uint32_t)(v_x1 >> 12); // /1024 => %RH
}

esp_err_t bme280_read(bme280_t* dev, float* temp_c, float* hum_rh, float* pres_pa)
{
    uint8_t d[8];
    ESP_ERROR_CHECK(rd(dev, BME280_REG_DATA, d, sizeof(d)));

    int32_t adc_P = (int32_t)((d[0] << 12) | (d[1] << 4) | (d[2] >> 4));
    int32_t adc_T = (int32_t)((d[3] << 12) | (d[4] << 4) | (d[5] >> 4));
    int32_t adc_H = (int32_t)((d[6] << 8) | d[7]);

    int32_t t01 = compensate_T(dev, adc_T);
    uint32_t p_pa = compensate_P(dev, adc_P);
    uint32_t h_q = compensate_H(dev, adc_H);

    if (temp_c)  *temp_c = t01 / 100.0f;
    if (pres_pa) *pres_pa = (float)p_pa;
    if (hum_rh)  *hum_rh = h_q / 1024.0f;

    return ESP_OK;
}