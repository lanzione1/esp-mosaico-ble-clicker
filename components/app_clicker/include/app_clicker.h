// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_gsp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque UI controller; ownership and threading contracts: ../README.md. */
typedef struct app_clicker *app_clicker_handle_t;

/** Action reported for the most recent scroll report. */
typedef enum {
    APP_CLICKER_ACTION_NONE = 0,  /**< Nothing sent since boot. */
    APP_CLICKER_ACTION_NEXT,      /**< Next button: wheel down (next sentence). */
    APP_CLICKER_ACTION_PREV,      /**< Previous button: wheel up (previous sentence). */
    APP_CLICKER_ACTION_SCROLL,    /**< Hold-to-scroll repeat: continuous wheel down. */
} app_clicker_action_t;

/** On-screen control commands forwarded to the application. */
typedef enum {
    APP_CLICKER_CMD_NEXT = 0,     /**< "下一句" tapped. */
    APP_CLICKER_CMD_PREV,         /**< "上一句" tapped. */
    APP_CLICKER_CMD_HOLD_START,   /**< "连滚" pressed; start continuous scroll. */
    APP_CLICKER_CMD_HOLD_STOP,    /**< "连滚" released or cancelled; stop scroll. */
} app_clicker_cmd_t;

/** Receives on-screen commands on the render task; must not block.
 * Queue them to a worker task instead of sending HID reports inline. */
typedef void (*app_clicker_cmd_fn)(void *ctx, app_clicker_cmd_t cmd);

/** Status snapshot consumed by the UI; value copy, no pointers. */
typedef struct {
    bool ble_connected;           /**< True while a host is connected over BLE HID. */
    bool ble_advertising;         /**< True while advertising and waiting for a host. */
    uint32_t sent_count;          /**< Scroll reports sent since boot (displayed mod 1000). */
    app_clicker_action_t last_action; /**< Most recent scroll action, or NONE. */
} app_clicker_status_t;

/** Fill out_status with the current device status; called on the render task.
 * May be NULL when no device status exists (PC preview); then status stays idle.
 * Must not block; out_status is non-NULL. */
typedef void (*app_clicker_status_fn)(void *ctx, app_clicker_status_t *out_status);

/** Create the clicker controller for ui; the caller owns *out_handle.
 * ui/out_handle must be non-NULL; ui must outlive the controller.
 * Registers the scene event callback; callbacks are delivered on the render task.
 * Returns ESP_GSP_OK or a GSP error; clears *out_handle on failure. */
esp_gsp_err_t app_clicker_create(esp_gsp_handle_t ui, app_clicker_status_fn status_fn,
                                 void *status_ctx, app_clicker_handle_t *out_handle);

/** Install or replace the on-screen command handler; NULL ignores commands.
 * handler_ctx must stay valid until app_clicker_destroy() succeeds. */
esp_gsp_err_t app_clicker_set_command_handler(app_clicker_handle_t handle,
                                              app_clicker_cmd_fn handler,
                                              void *handler_ctx);

/** Copy diagnostics to out_snapshot; both arguments must be non-NULL.
 * Call on the UI loop or after dispatch stops; this is not a cross-thread read.
 * Returns ESP_GSP_OK or ESP_GSP_ERR_INVALID_ARG; output unchanged on error. */
esp_gsp_err_t app_clicker_read(app_clicker_handle_t handle, app_clicker_status_t *out_snapshot);

/** Detach the polling timer, release the controller and clear *handle.
 * Quiesce event/timer dispatch first and keep the borrowed ui alive.
 * Returns ESP_GSP_OK or a GSP error; retains the handle if cleanup fails. */
esp_gsp_err_t app_clicker_destroy(app_clicker_handle_t *handle);

#ifdef __cplusplus
}
#endif
