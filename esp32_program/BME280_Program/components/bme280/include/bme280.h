#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

    typedef struct {
        // i2c device handle 
        i2c_master_dev_handle_t i2c_dev;
        uint8_t addr;

        // Calibration data 
        uint16_t dig_T1; int16_t dig_T2, dig_T3;
        uint16_t dig_P1; int16_t dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;
        uint8_t  dig_H1, dig_H3;
        int16_t  dig_H2, dig_H4, dig_H5;
        int8_t   dig_H6;

        int32_t t_fine; // internal for compensation
    } bme280_t;

    typedef struct {
        // Oversampling values: 0=skip, 1=x1, 2=x2, 3=x4, 4=x8, 5=x16
        uint8_t osrs_t;
        uint8_t osrs_p;
        uint8_t osrs_h;

        // mode: 0=sleep, 1/2=forced, 3=normal
        uint8_t mode;

        // IIR filter: 0=off, 1=2, 2=4, 3=8, 4=16
        uint8_t filter;

        // standby time (t_sb): 0..7 (datasheet mapping)
        uint8_t standby;
    } bme280_cfg_t;

    // addr = 0 => auto-detect (try 0x76 then 0x77 by reading chip id)
    esp_err_t bme280_init(bme280_t* dev, i2c_master_bus_handle_t bus, uint8_t addr);

    // Configure oversampling/mode/filter/standby
    esp_err_t bme280_configure(bme280_t* dev, const bme280_cfg_t* cfg);

    // Read compensated values
    esp_err_t bme280_read(bme280_t* dev, float* temp_c, float* hum_rh, float* pres_pa);

#ifdef __cplusplus
}
#endif