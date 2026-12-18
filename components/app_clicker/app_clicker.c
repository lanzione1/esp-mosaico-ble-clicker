// SPDX-License-Identifier: Apache-2.0

#include "app_clicker.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "bundle_gsp.h"

/* Only this implementation observes and mutates timer/display state. */
struct app_clicker {
    esp_gsp_handle_t ui;
    void *timer;
    app_clicker_status_fn status_fn;
    void *status_ctx;
    app_clicker_cmd_fn cmd_fn;
    void *cmd_ctx;
    app_clicker_status_t snapshot;
    char shown_state[16];
    char shown_last[16];
    char shown_count[8];
    bool shown_live;
    bool shown_wait;
    esp_gsp_err_t last_error;
};

#define STATUS_POLL_MS 100
#define COUNT_DIGITS 3

static void remember_error(struct app_clicker *state, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        state->last_error = err;
    }
}

static const char *state_text(const app_clicker_status_t *status)
{
    if (status->ble_connected) {
        return "已连接";
    }
    return status->ble_advertising ? "广播中" : "启动中";
}

static const char *action_text(app_clicker_action_t action)
{
    switch (action) {
    case APP_CLICKER_ACTION_NEXT:
        return "下一句";
    case APP_CLICKER_ACTION_PREV:
        return "上一句";
    case APP_CLICKER_ACTION_SCROLL:
        return "连滚";
    default:
        return "无";
    }
}

static void apply_status(struct app_clicker *state)
{
    const app_clicker_status_t *status = &state->snapshot;
    const char *state_value = state_text(status);
    if (strcmp(state_value, state->shown_state) != 0) {
        remember_error(state, gsp_clicker_state_set_text(state->ui, state_value));
        snprintf(state->shown_state, sizeof(state->shown_state), "%s", state_value);
    }

    const char *last_value = action_text(status->last_action);
    if (strcmp(last_value, state->shown_last) != 0) {
        remember_error(state, gsp_clicker_last_set_text(state->ui, last_value));
        snprintf(state->shown_last, sizeof(state->shown_last), "%s", last_value);
    }

    char count_value[COUNT_DIGITS + 1];
    snprintf(count_value, sizeof(count_value), "%0*u", COUNT_DIGITS,
             (unsigned)(status->sent_count % 1000U));
    if (strcmp(count_value, state->shown_count) != 0) {
        remember_error(state, gsp_clicker_count_set_text(state->ui, count_value));
        snprintf(state->shown_count, sizeof(state->shown_count), "%s", count_value);
    }

    const bool live = status->ble_connected;
    if (live != state->shown_live) {
        remember_error(state, gsp_clicker_dot_live_set_visible(state->ui, live));
        state->shown_live = live;
    }
    const bool wait = !status->ble_connected && status->ble_advertising;
    if (wait != state->shown_wait) {
        remember_error(state, gsp_clicker_dot_wait_set_visible(state->ui, wait));
        state->shown_wait = wait;
    }
}

static void clicker_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_clicker *state = ctx;
    (void)ui;
    if (state->status_fn) {
        app_clicker_status_t fresh = {0};
        state->status_fn(state->status_ctx, &fresh);
        state->snapshot = fresh;
    }
    apply_status(state);
}

/* Translates the three on-screen buttons into non-blocking app commands. */
static void clicker_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_clicker *state = ctx;
    (void)ui;
    if (!event || event->type != ESP_GSP_EVENT_CALL || !state->cmd_fn) {
        return;
    }
    app_clicker_cmd_t cmd;
    if (gsp_clicker_event_is_next_click(event)) {
        cmd = APP_CLICKER_CMD_NEXT;
    } else if (gsp_clicker_event_is_prev_click(event)) {
        cmd = APP_CLICKER_CMD_PREV;
    } else if (gsp_clicker_event_is_hold_start(event)) {
        cmd = APP_CLICKER_CMD_HOLD_START;
    } else if (gsp_clicker_event_is_hold_stop(event)) {
        cmd = APP_CLICKER_CMD_HOLD_STOP;
    } else {
        return;
    }
    state->cmd_fn(state->cmd_ctx, cmd);
}

esp_gsp_err_t app_clicker_set_command_handler(app_clicker_handle_t handle,
                                              app_clicker_cmd_fn handler,
                                              void *handler_ctx)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    handle->cmd_fn = handler;
    handle->cmd_ctx = handler_ctx;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_clicker_create(esp_gsp_handle_t ui, app_clicker_status_fn status_fn,
                                 void *status_ctx, app_clicker_handle_t *out_handle)
{
    if (!out_handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;
    if (!ui) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_clicker *state = calloc(1, sizeof(*state));
    if (!state) {
        return ESP_GSP_ERR_NO_MEM;
    }
    state->ui = ui;
    state->status_fn = status_fn;
    state->status_ctx = status_ctx;

    /* Publish an explicit initial frame; later updates come from the poll timer. */
    remember_error(state, gsp_clicker_state_set_text(ui, "启动中"));
    remember_error(state, gsp_clicker_last_set_text(ui, "无"));
    remember_error(state, gsp_clicker_count_set_text(ui, "000"));
    remember_error(state, gsp_clicker_dot_live_set_visible(ui, false));
    remember_error(state, gsp_clicker_dot_wait_set_visible(ui, false));
    if (state->last_error != ESP_GSP_OK) {
        const esp_gsp_err_t err = state->last_error;
        free(state);
        return err;
    }
    snprintf(state->shown_state, sizeof(state->shown_state), "启动中");
    snprintf(state->shown_last, sizeof(state->shown_last), "无");
    snprintf(state->shown_count, sizeof(state->shown_count), "000");

    state->timer = esp_gsp_timer_create(ui, STATUS_POLL_MS, clicker_tick, state);
    if (!state->timer) {
        free(state);
        return ESP_GSP_ERR_NO_MEM;
    }
    const esp_gsp_err_t event_err = esp_gsp_on_event(ui, clicker_event, state);
    if (event_err != ESP_GSP_OK) {
        const esp_gsp_err_t timer_err = esp_gsp_timer_delete(ui, state->timer);
        if (timer_err != ESP_GSP_OK) {
            /* Keep the coherent state; a later destroy can retry cleanup. */
            *out_handle = state;
            return timer_err;
        }
        state->timer = NULL;
        free(state);
        return event_err;
    }
    *out_handle = state;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_clicker_read(app_clicker_handle_t handle, app_clicker_status_t *out_snapshot)
{
    if (!handle || !out_snapshot) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_snapshot = handle->snapshot;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_clicker_destroy(app_clicker_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_clicker *state = *handle;
    if (!state) {
        return ESP_GSP_OK;
    }
    const esp_gsp_err_t event_err = esp_gsp_on_event(state->ui, NULL, NULL);
    if (event_err != ESP_GSP_OK) {
        return event_err;
    }
    if (state->timer) {
        const esp_gsp_err_t err = esp_gsp_timer_delete(state->ui, state->timer);
        if (err != ESP_GSP_OK) {
            return err;
        }
        state->timer = NULL;
    }
    free(state);
    *handle = NULL;
    return ESP_GSP_OK;
}
