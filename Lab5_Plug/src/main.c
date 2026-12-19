#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_devices.h"
#include "app_network.h"

#define RELAY_PIN  26
#define BUTTON_PIN 27
#define LED_PIN 2
#define RELAY_ACTIVE_LEVEL 0

static const char *TAG = "app_plug";
static esp_rmaker_device_t *plug_device;
static bool current_state = false;
static SemaphoreHandle_t state_mutex;
static esp_rmaker_param_t *power_param;

static void app_driver_set_state(bool state) {
    current_state = state;
    ESP_ERROR_CHECK(gpio_set_level(RELAY_PIN, state ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL)); // active-low relay
    ESP_ERROR_CHECK(gpio_set_level(LED_PIN, state));
    ESP_LOGI(TAG, "Relay %s: GPIO%d=%d", state ? "ON" : "OFF", RELAY_PIN,
        state ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL);
}

static esp_err_t write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
            const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx) {
    if (strcmp(esp_rmaker_param_get_name(param), ESP_RMAKER_DEF_POWER_NAME) == 0) {
        if (val.type != RMAKER_VAL_TYPE_BOOLEAN) return ESP_ERR_INVALID_ARG;
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        app_driver_set_state(val.val.b);
        esp_err_t err = esp_rmaker_param_update(param, val);
        xSemaphoreGive(state_mutex);
        return err;
    }
    return ESP_OK;
}

static void button_task(void *arg) {
    gpio_num_t pin = (gpio_num_t)(intptr_t)arg;
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    int previous = gpio_get_level(pin);
    ESP_LOGI(TAG, "Button ready: GPIO%d=%d (released=1, pressed=0)", pin, previous);
    if (!previous) ESP_LOGW(TAG, "Button is held LOW at startup; release it and check button contacts");

    while (1) {
        int level = gpio_get_level(pin);
        if (level != previous) {
            vTaskDelay(pdMS_TO_TICKS(50));
            if (gpio_get_level(pin) != level) continue;
            previous = level;
            ESP_LOGI(TAG, "GPIO%d button %s", pin, level ? "released" : "pressed");
            if (level == 0) {
                xSemaphoreTake(state_mutex, portMAX_DELAY);
                app_driver_set_state(!current_state);
                if (power_param) {
                    esp_err_t err = esp_rmaker_param_update_and_report(power_param,
                        esp_rmaker_bool(current_state));
                    if (err != ESP_OK) ESP_LOGW(TAG, "Power report failed: %s", esp_err_to_name(err));
                }
                xSemaphoreGive(state_mutex);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void) {
    state_mutex = xSemaphoreCreateMutex();
    if (!state_mutex) abort();
    ESP_ERROR_CHECK(gpio_reset_pin(RELAY_PIN));
    ESP_ERROR_CHECK(gpio_reset_pin(LED_PIN));
    ESP_ERROR_CHECK(gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT));
    // Set the inactive level before enabling the output to avoid a startup pulse.
    app_driver_set_state(false);
    ESP_ERROR_CHECK(gpio_set_direction(RELAY_PIN, GPIO_MODE_OUTPUT));
    if (xTaskCreate(button_task, "button_task", 4096, (void *)(intptr_t)BUTTON_PIN, 5, NULL) != pdPASS) abort();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    // 1. Initialize network and provisioning (creates rmaker_claim endpoint)
    app_network_init();   

    esp_rmaker_config_t rainmaker_cfg = { .enable_time_sync = false };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, "ESP32 Plug", "Switch");
    if (!node) {
        ESP_LOGE(TAG, "Could not initialize node");
        return; // Local button control remains available without RainMaker.
    }

    plug_device = esp_rmaker_switch_device_create("Plug", NULL, false);
    if (!plug_device) {
        ESP_LOGE(TAG, "Could not create plug device; local button remains available");
        return;
    }
    ESP_ERROR_CHECK(esp_rmaker_device_add_cb(plug_device, write_cb, NULL));
    ESP_ERROR_CHECK(esp_rmaker_node_add_device(node, plug_device));

    // 2. Start RainMaker
    err = esp_rmaker_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "RainMaker start failed: %s; local button remains available", esp_err_to_name(err));
        return;
    }
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    power_param = esp_rmaker_device_get_param_by_name(plug_device, ESP_RMAKER_DEF_POWER_NAME);
    if (power_param) ESP_ERROR_CHECK(esp_rmaker_param_update(power_param, esp_rmaker_bool(current_state)));
    xSemaphoreGive(state_mutex);

    // 3. Start provisioning (generates QR code and handles claiming)
    err = app_network_start(POP_TYPE_RANDOM);
    if (err != ESP_OK) ESP_LOGE(TAG, "Network start failed: %s; local button remains available", esp_err_to_name(err));
}
