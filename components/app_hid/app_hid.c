// SPDX-License-Identifier: Apache-2.0

#include "app_hid.h"

#include <stdatomic.h>

#include "esp_check.h"
#include "esp_hid_gap.h"
#include "esp_hidd.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app_hid";

#define HID_DEVICE_NAME "Mosaico Clicker"
#define HID_BATTERY_LEVEL 80
#define HID_WHEEL_GAP_MS 18
#define HID_WHEEL_MAX_STEPS 3

/* 4-byte boot-style mouse report: buttons, dx, dy, wheel. */
static const unsigned char mouse_report_map[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x05, 0x09,        //     Usage Page (Button)
    0x19, 0x01,        //     Usage Minimum (Button 1)
    0x29, 0x03,        //     Usage Maximum (Button 3)
    0x15, 0x00,        //     Logical Minimum (0)
    0x25, 0x01,        //     Logical Maximum (1)
    0x95, 0x03,        //     Report Count (3)
    0x75, 0x01,        //     Report Size (1)
    0x81, 0x02,        //     Input (Data,Var,Abs)
    0x95, 0x01,        //     Report Count (1)
    0x75, 0x05,        //     Report Size (5)
    0x81, 0x03,        //     Input (Const,Var,Abs)
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x09, 0x38,        //     Usage (Wheel)
    0x15, 0x81,        //     Logical Minimum (-127)
    0x25, 0x7F,        //     Logical Maximum (127)
    0x75, 0x08,        //     Report Size (8)
    0x95, 0x03,        //     Report Count (3)
    0x81, 0x06,        //     Input (Data,Var,Rel)
    0xC0,              //   End Collection
    0xC0               // End Collection
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    {
        .data = mouse_report_map,
        .len = sizeof(mouse_report_map),
    },
};

static esp_hid_device_config_t s_hid_config = {
    .vendor_id         = 0x16C0,
    .product_id        = 0x05DF,
    .version           = 0x0100,
    .device_name       = HID_DEVICE_NAME,
    .manufacturer_name = "Espressif",
    .serial_number     = "1234567890",
    .report_maps       = s_report_maps,
    .report_maps_len   = 1,
};

static esp_hidd_dev_t *s_hid_dev;
static atomic_bool s_connected;
static atomic_bool s_advertising;
static atomic_bool s_started;

/* Referenced by esp_hid_gap.c once link security completes; no demo task needed. */
void ble_hid_task_start_up(void)
{
}

static void remember_advertising(esp_err_t err)
{
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "advertising start failed: %s", esp_err_to_name(err));
    }
    atomic_store(&s_advertising, err == ESP_OK);
}

static void hidd_event_cb(void *handler_args, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)handler_args;
    (void)base;
    esp_hidd_event_t event = (esp_hidd_event_t)id;
    esp_hidd_event_data_t *param = (esp_hidd_event_data_t *)event_data;

    switch (event) {
    case ESP_HIDD_START_EVENT:
        ESP_LOGI(TAG, "HID device started, advertising as \"%s\"", HID_DEVICE_NAME);
        remember_advertising(esp_hid_ble_gap_adv_start());
        break;
    case ESP_HIDD_CONNECT_EVENT:
        ESP_LOGI(TAG, "host connected");
        atomic_store(&s_advertising, false);
        atomic_store(&s_connected, true);
        break;
    case ESP_HIDD_PROTOCOL_MODE_EVENT:
        ESP_LOGI(TAG, "protocol mode[%u]: %s", param->protocol_mode.map_index,
                 param->protocol_mode.protocol_mode ? "REPORT" : "BOOT");
        break;
    case ESP_HIDD_CONTROL_EVENT:
        ESP_LOGI(TAG, "control[%u]: %sSUSPEND", param->control.map_index,
                 param->control.control ? "EXIT_" : "");
        break;
    case ESP_HIDD_OUTPUT_EVENT:
        ESP_LOGI(TAG, "output[%u]: id=%u len=%u", param->output.map_index,
                 param->output.report_id, param->output.length);
        break;
    case ESP_HIDD_FEATURE_EVENT:
        ESP_LOGI(TAG, "feature[%u]: id=%u len=%u", param->feature.map_index,
                 param->feature.report_id, param->feature.length);
        break;
    case ESP_HIDD_DISCONNECT_EVENT:
        ESP_LOGI(TAG, "host disconnected (%s), advertising again",
                 esp_hid_disconnect_reason_str(esp_hidd_dev_transport_get(param->disconnect.dev),
                                               param->disconnect.reason));
        atomic_store(&s_connected, false);
        /* Drop any partially held report so the next session starts clean. */
        if (s_hid_dev) {
            uint8_t zero[4] = {0};
            esp_hidd_dev_input_set(s_hid_dev, 0, 0, zero, sizeof(zero));
        }
        remember_advertising(esp_hid_ble_gap_adv_start());
        break;
    case ESP_HIDD_STOP_EVENT:
        ESP_LOGI(TAG, "HID device stopped");
        atomic_store(&s_connected, false);
        atomic_store(&s_advertising, false);
        break;
    default:
        break;
    }
}

esp_err_t app_hid_start(void)
{
    if (atomic_load(&s_started)) {
        return ESP_OK;
    }
    esp_err_t ret = esp_hid_gap_init(HID_DEV_MODE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_hid_gap_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = esp_hid_ble_gap_adv_init(ESP_HID_APPEARANCE_MOUSE, s_hid_config.device_name);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_hid_ble_gap_adv_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = esp_ble_gatts_register_callback(esp_hidd_gatts_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GATTS register callback failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = esp_hidd_dev_init(&s_hid_config, ESP_HID_TRANSPORT_BLE, hidd_event_cb, &s_hid_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_hidd_dev_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    (void)esp_hidd_dev_battery_set(s_hid_dev, HID_BATTERY_LEVEL);
    atomic_store(&s_started, true);
    ESP_LOGI(TAG, "BLE HID mouse \"%s\" initialized", HID_DEVICE_NAME);
    return ESP_OK;
}

app_hid_state_t app_hid_state(void)
{
    if (atomic_load(&s_connected)) {
        return APP_HID_STATE_CONNECTED;
    }
    return atomic_load(&s_advertising) ? APP_HID_STATE_ADVERTISING : APP_HID_STATE_INIT;
}

bool app_hid_connected(void)
{
    return atomic_load(&s_connected);
}

esp_err_t app_hid_scroll(int8_t direction, uint8_t steps)
{
    if (!atomic_load(&s_connected) || s_hid_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (direction == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (steps == 0) {
        steps = 1;
    } else if (steps > HID_WHEEL_MAX_STEPS) {
        steps = HID_WHEEL_MAX_STEPS;
    }
    const int8_t wheel = direction < 0 ? -1 : 1;
    uint8_t report[4] = {0};
    for (uint8_t i = 0; i < steps; ++i) {
        report[3] = (uint8_t)wheel;
        esp_err_t err = esp_hidd_dev_input_set(s_hid_dev, 0, 0, report, sizeof(report));
        if (err != ESP_OK) {
            return err;
        }
        vTaskDelay(pdMS_TO_TICKS(HID_WHEEL_GAP_MS));
    }
    report[3] = 0;
    return esp_hidd_dev_input_set(s_hid_dev, 0, 0, report, sizeof(report));
}
