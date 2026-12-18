// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Connection lifecycle of the BLE HID mouse. */
typedef enum {
    APP_HID_STATE_INIT = 0,   /**< Stack starting or stopped; not discoverable. */
    APP_HID_STATE_ADVERTISING,/**< Discoverable as "Mosaico Clicker"; no host connected. */
    APP_HID_STATE_CONNECTED,  /**< Bonded host connected; scroll reports are forwarded. */
} app_hid_state_t;

/** Start the BLE HID mouse ("Mosaico Clicker") and begin advertising.
 * Requires nvs_flash_init() to have succeeded. Call once from the startup task.
 * Returns ESP_OK or an ESP-IDF/esp_hid error; logs details on failure. */
esp_err_t app_hid_start(void);

/** Current connection state; safe to call from any task. */
app_hid_state_t app_hid_state(void);

/** True when a host is connected and input reports can be sent. */
bool app_hid_connected(void);

/** Send a relative wheel scroll: direction < 0 scrolls down (next sentence),
 * direction > 0 scrolls up (previous sentence), steps is clamped to 1..3.
 * Returns ESP_OK when queued, ESP_ERR_INVALID_STATE without a host, or a send error. */
esp_err_t app_hid_scroll(int8_t direction, uint8_t steps);

#ifdef __cplusplus
}
#endif
