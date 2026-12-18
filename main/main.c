// SPDX-License-Identifier: Apache-2.0
#include <stdint.h>

#include "app_clicker.h"
#include "app_display.h"
#include "app_hid.h"
#include "bsp/esp_mosaico.h"
#include "esp_check.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs_flash.h"
#include "ui_bundle.h"

static const char *TAG = "ble_clicker";

/* Hold-to-scroll cadence driven by the on-screen buttons. */
#define CLICKER_REPEAT_MS      150
#define CLICKER_REPEAT_POLL_MS 10
#define CLICKER_QUEUE_LEN      8

/* Status shared between the clicker task (writer) and the UI poll (reader). */
static volatile uint32_t s_sent_count;
static volatile uint8_t s_last_action = APP_CLICKER_ACTION_NONE;

/* The composition root retains owned handles, never controller internals. */
static struct {
    esp_gsp_handle_t ui;
    app_clicker_handle_t controller;
    QueueHandle_t commands;
    TaskHandle_t clicker_task;
} application;

static void clicker_status_provider(void *ctx, app_clicker_status_t *out_status)
{
    (void)ctx;
    const app_hid_state_t hid = app_hid_state();
    *out_status = (app_clicker_status_t) {
        .ble_connected = hid == APP_HID_STATE_CONNECTED,
        .ble_advertising = hid == APP_HID_STATE_ADVERTISING,
        .sent_count = s_sent_count,
        .last_action = (app_clicker_action_t)s_last_action,
    };
}

static void clicker_haptic(uint32_t ms)
{
    if (ms == 0) {
        return;
    }
    (void)bsp_motor_set(true);
    vTaskDelay(pdMS_TO_TICKS(ms));
    (void)bsp_motor_set(false);
}

static void clicker_send(app_clicker_action_t action, int8_t direction, uint8_t steps,
                         uint32_t buzz_ms)
{
    const esp_err_t err = app_hid_scroll(direction, steps);
    if (err == ESP_OK) {
        s_last_action = (uint8_t)action;
        s_sent_count = s_sent_count + 1U;
        clicker_haptic(buzz_ms);
    } else if (err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "scroll send failed: %s", esp_err_to_name(err));
    }
}

/* Called on the render task: only enqueue, never block or touch HID. */
static void clicker_on_command(void *ctx, app_clicker_cmd_t cmd)
{
    (void)ctx;
    const uint8_t queued = (uint8_t)cmd;
    if (xQueueSend(application.commands, &queued, 0) != pdTRUE) {
        ESP_LOGD(TAG, "command queue full; dropped %u", (unsigned)queued);
    }
}

/* Drains on-screen button commands and drives the wheel, haptics and repeat. */
static void clicker_task(void *arg)
{
    (void)arg;
    bool holding = false;
    TickType_t last_repeat = 0;

    ESP_LOGI(TAG, "clicker ready: touch buttons prev/next/hold");
    clicker_haptic(30);

    while (1) {
        const TickType_t wait = holding ? pdMS_TO_TICKS(CLICKER_REPEAT_POLL_MS)
                                        : portMAX_DELAY;
        uint8_t raw = 0;
        if (xQueueReceive(application.commands, &raw, wait) == pdTRUE) {
            switch ((app_clicker_cmd_t)raw) {
            case APP_CLICKER_CMD_NEXT:
                clicker_send(APP_CLICKER_ACTION_NEXT, -1, 1, 18);
                break;
            case APP_CLICKER_CMD_PREV:
                clicker_send(APP_CLICKER_ACTION_PREV, 1, 1, 14);
                break;
            case APP_CLICKER_CMD_HOLD_START:
                if (!holding) {
                    holding = true;
                    last_repeat = xTaskGetTickCount();
                    clicker_send(APP_CLICKER_ACTION_SCROLL, -1, 1, 12);
                }
                break;
            case APP_CLICKER_CMD_HOLD_STOP:
                holding = false;
                break;
            default:
                break;
            }
        }
        if (holding &&
            (xTaskGetTickCount() - last_repeat) >= pdMS_TO_TICKS(CLICKER_REPEAT_MS)) {
            clicker_send(APP_CLICKER_ACTION_SCROLL, -1, 1, 5);
            last_repeat = xTaskGetTickCount();
        }
    }
}

static esp_err_t clicker_hardware_init(void)
{
    ESP_RETURN_ON_ERROR(bsp_motor_init(), TAG, "motor init failed");
    return ESP_OK;
}

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    /* Recovery must remain reachable even when the UI bundle cannot be loaded. */
    iris_ota_support_start();

    esp_gsp_config_t config;
    const esp_err_t err = ui_bundle_open(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GSP UI unavailable (0x%x); Recovery RPC remains active", err);
        return;
    }
    esp_gsp_esp_lcd_config_t display;
    const esp_err_t display_err = app_display_init(&display);
    if (display_err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable (0x%x); Recovery RPC remains active", display_err);
        return;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&config, &display, &application.ui));
    ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));

    application.commands = xQueueCreate(CLICKER_QUEUE_LEN, sizeof(uint8_t));
    if (!application.commands) {
        ESP_LOGE(TAG, "command queue creation failed");
        return;
    }
    ESP_ERROR_CHECK(app_clicker_create(application.ui, clicker_status_provider, NULL,
                                       &application.controller));
    ESP_ERROR_CHECK(app_clicker_set_command_handler(application.controller,
                                                    clicker_on_command, NULL));

    ESP_ERROR_CHECK(clicker_hardware_init());
    const BaseType_t task_ok = xTaskCreate(clicker_task, "clicker", 3 * 1024, NULL,
                                           configMAX_PRIORITIES - 3, &application.clicker_task);
    if (task_ok != pdPASS) {
        ESP_LOGE(TAG, "clicker task creation failed");
        return;
    }

    const esp_err_t hid_err = app_hid_start();
    if (hid_err != ESP_OK) {
        ESP_LOGE(TAG, "BLE HID unavailable (%s); UI stays up for diagnostics",
                 esp_err_to_name(hid_err));
        return;
    }
    ESP_LOGI(TAG, "Mosaico Clicker ready: tap on-screen buttons; pair \"Mosaico Clicker\"");
}
