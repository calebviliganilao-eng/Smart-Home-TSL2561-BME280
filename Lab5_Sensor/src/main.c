#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "tsl2561_lux.h"
#include "bmp280.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "app_network.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_standard_params.h"

#define I2C_PORT I2C_NUM_0
#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_SPEED 100000

static const char *TAG = "sensor";
static esp_rmaker_param_t *light_param;
static esp_rmaker_param_t *temperature_param;
static esp_rmaker_param_t *status_param;
static bmp280_t bme280;
static bool bme280_ready;
static i2c_dev_t light_device = {
    .port = I2C_PORT,
    .addr = 0x39,
    .cfg = {
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .sda_pullup_en = true,
        .scl_pullup_en = true,
        .master.clk_speed = I2C_SPEED,
    },
};

/* Probe without changing a device handle that already belongs to an address. */
static esp_err_t select_address(i2c_dev_t *dev, uint8_t address)
{
    if (dev->addr == address) return ESP_OK;
    esp_err_t err = i2c_dev_delete_mutex(dev);
    if (err != ESP_OK) return err;
    dev->addr = address;
    return i2c_dev_create_mutex(dev);
}

static esp_err_t find_address(i2c_dev_t *dev, const uint8_t *addresses, size_t count)
{
    i2c_dev_t probe = { .port = I2C_PORT };
    probe.cfg = dev->cfg;
    for (size_t i = 0; i < count; i++) {
        probe.addr = addresses[i];
        if (i2c_dev_probe(&probe, I2C_DEV_WRITE) == ESP_OK)
            return select_address(dev, addresses[i]);
    }
    return ESP_ERR_NOT_FOUND;
}

static int light_intensity(uint32_t lux)
{
    return lux > 2048 ? 100 : (int)(lux * 100 / 2048);
}

/* ================= TSL2561 SENSOR ================= */

static esp_err_t tsl2561_write(uint8_t reg, uint8_t value)
{
    return i2c_dev_write_reg(&light_device, 0x80 | reg, &value, 1);
}

static esp_err_t tsl2561_read(uint8_t command, uint8_t *data, size_t length)
{
    return i2c_dev_read_reg(&light_device, command, data, length);
}

static esp_err_t tsl2561_read_lux(float *lux)
{
    uint8_t id;
    const uint8_t addresses[] = {0x39, 0x29, 0x49};
    esp_err_t err = find_address(&light_device, addresses, sizeof(addresses));
    if (err != ESP_OK) return err;
    err = tsl2561_read(0x8A, &id, 1);
    if (err != ESP_OK) return err;
    /* These coefficients are for T/FN/CL packages, not the CS package. */
    if ((id & 0xF0) != 0x50) return ESP_ERR_NOT_SUPPORTED;

    /* Restart each sample so reconnecting the sensor recovers automatically. */
    err = tsl2561_write(0x00, 0x00);
    if (err != ESP_OK) return err;
    err = tsl2561_write(0x01, 0x02); /* 402 ms, 1x gain. */
    if (err != ESP_OK) return err;
    err = tsl2561_write(0x00, 0x03);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(450));
    /* Freeze the completed conversion before reading both channel words. */
    err = tsl2561_write(0x00, 0x00);
    if (err != ESP_OK) return err;

    uint8_t broadband[2], infrared[2];
    err = tsl2561_read(0xAC, broadband, sizeof(broadband));
    if (err != ESP_OK) return err;
    err = tsl2561_read(0xAE, infrared, sizeof(infrared));
    if (err != ESP_OK) return err;
    *lux = tsl2561_lux(broadband[0] | (broadband[1] << 8),
                       infrared[0] | (infrared[1] << 8));
    return isfinite(*lux) ? ESP_OK : ESP_ERR_INVALID_STATE;
}

static esp_err_t bme280_init(void)
{
    bmp280_params_t params;
    esp_err_t err = bmp280_init_default_params(&params);
    if (err != ESP_OK) return err;
    const uint8_t addresses[] = {0x76, 0x77};
    err = find_address(&bme280.i2c_dev, addresses, sizeof(addresses));
    if (err != ESP_OK) return err;
    uint8_t id = 0;
    err = i2c_dev_read_reg(&bme280.i2c_dev, 0xD0, &id, 1);
    if (err != ESP_OK) return err;
    if (id != BME280_CHIP_ID) {
        ESP_LOGW(TAG, "Address 0x%02X has ID 0x%02X, expected BME280 ID 0x60", bme280.i2c_dev.addr, id);
        return ESP_ERR_NOT_SUPPORTED;
    }
    err = bmp280_init(&bme280, &params);
    if (err == ESP_OK) ESP_LOGI(TAG, "BME280 ready at 0x%02X", bme280.i2c_dev.addr);
    return err;
}

/* ================= SENSOR TASK ================= */

static void sensor_task(void *arg)
{
    (void)arg;
    while (true) {
        float lux = 0.0f;
        float temperature = 0.0f, pressure = 0.0f, humidity = 0.0f;
        esp_err_t light_err = tsl2561_read_lux(&lux);
        esp_err_t bme_err = bme280_ready ? ESP_OK : bme280_init();
        if (bme_err == ESP_OK) {
            bme_err = bmp280_read_float(&bme280, &temperature, &pressure, &humidity);
        }
        bme280_ready = bme_err == ESP_OK;
        bool light_valid = light_err == ESP_OK;
        bool temperature_valid = bme_err == ESP_OK;
        int intensity = light_valid ? light_intensity((uint32_t)lux) : 0;
        if (light_valid) {
            esp_err_t report = esp_rmaker_param_update_and_report(
                light_param, esp_rmaker_int(intensity));
            if (report != ESP_OK) {
                ESP_LOGW(TAG, "Light report failed: %s", esp_err_to_name(report));
            }
            ESP_LOGI(TAG, "Light: %d%% (%.1f lux)", intensity, lux);
        } else {
            ESP_LOGW(TAG, "TSL2561 read failed: %s", esp_err_to_name(light_err));
        }
        if (temperature_valid) {
            esp_err_t report = esp_rmaker_param_update_and_report(
                temperature_param, esp_rmaker_float(temperature));
            if (report != ESP_OK) {
                ESP_LOGW(TAG, "Temperature report failed: %s", esp_err_to_name(report));
            }
            ESP_LOGI(TAG, "Temperature: %.1f C, humidity: %.1f%%, pressure: %.1f hPa",
                     temperature, humidity, pressure / 100.0f);
        } else {
            ESP_LOGW(TAG, "BME280 read failed: %s", esp_err_to_name(bme_err));
        }
        esp_err_t report = esp_rmaker_param_update_and_report(status_param,
            esp_rmaker_str(light_valid && temperature_valid ? "OK" : "Sensor error"));
        if (report != ESP_OK) {
            ESP_LOGW(TAG, "Status report failed: %s", esp_err_to_name(report));
        }
        if (!light_valid || !temperature_valid) {
            ESP_LOGW(TAG, "I2C SDA21=%d SCL22=%d (idle should be 1/1); check sensor power, ground and pull-ups",
                gpio_get_level(I2C_SDA), gpio_get_level(I2C_SCL));
        }
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

/* ================= MAIN APPLICATION ================= */

void app_main(void)
{
    /* Initialize NVS */
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {

        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    ESP_ERROR_CHECK(err);

    /* Initialize shared I2C bus and sensors. */
    ESP_ERROR_CHECK(i2cdev_init());
    ESP_ERROR_CHECK(i2c_dev_create_mutex(&light_device));
    ESP_ERROR_CHECK(bmp280_init_desc(&bme280, 0x76, I2C_PORT, I2C_SDA, I2C_SCL));
    bme280.i2c_dev.cfg = light_device.cfg;
    ESP_LOGI(TAG, "Sensor firmware: TSL2561 and BME280 on SDA=21, SCL=22 at 100 kHz");

    app_network_init();

    /* Initialize ESP RainMaker */
    esp_rmaker_config_t rainmaker_config = {
        .enable_time_sync = false
    };

    esp_rmaker_node_t *node =
        esp_rmaker_node_init(
            &rainmaker_config,
            "ESP32 Sensor",
            "Sensor"
        );

    if (!node) {
        ESP_LOGE(TAG, "Could not initialize node");
        abort();
    }

    esp_rmaker_device_t *device = esp_rmaker_device_create(
        "Sensor", "esp.device.sensor", NULL);
    light_param = esp_rmaker_param_create("light-intensity", ESP_RMAKER_PARAM_INTENSITY,
        esp_rmaker_int(0), PROP_FLAG_READ);
    temperature_param = esp_rmaker_temperature_param_create("temperature", 0);
    status_param = esp_rmaker_param_create(
        "Sensor Status", "custom.param.sensor-status",
        esp_rmaker_str("Waiting for sensor"), PROP_FLAG_READ);
    if (!device || !light_param || !temperature_param || !status_param) {
        ESP_LOGE(TAG, "Could not create sensor parameters");
        abort();
    }
    ESP_ERROR_CHECK(esp_rmaker_param_add_bounds(light_param, esp_rmaker_int(0),
        esp_rmaker_int(100), esp_rmaker_int(1)));
    ESP_ERROR_CHECK(esp_rmaker_param_add_ui_type(light_param, ESP_RMAKER_UI_TEXT));
    ESP_ERROR_CHECK(esp_rmaker_param_add_ui_type(status_param, ESP_RMAKER_UI_TEXT));
    ESP_ERROR_CHECK(esp_rmaker_device_add_param(device, light_param));
    ESP_ERROR_CHECK(esp_rmaker_device_add_param(device, temperature_param));
    ESP_ERROR_CHECK(esp_rmaker_device_add_param(device, status_param));
    ESP_ERROR_CHECK(esp_rmaker_device_assign_primary_param(device, light_param));
    ESP_ERROR_CHECK(esp_rmaker_node_add_device(node, device));

    ESP_ERROR_CHECK(esp_rmaker_start());

    /* Start the sensor task on core 1. */
    BaseType_t task_result = xTaskCreatePinnedToCore(
        sensor_task,
        "sensor_task",
        4096,
        NULL,
        5,
        NULL,
        1
    );

    if (task_result != pdPASS) {
        ESP_LOGE(TAG, "Could not create sensor task");
        abort();
    }

    ESP_ERROR_CHECK(app_network_start(POP_TYPE_RANDOM));
}
