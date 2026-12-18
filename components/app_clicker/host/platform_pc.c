// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "app_clicker.h"
#include "gsp_sim_bridge.h"

/* PC preview has no BLE radio: report an advertising device with no traffic. */
static void preview_status(void *ctx, app_clicker_status_t *out_status)
{
    (void)ctx;
    *out_status = (app_clicker_status_t) {
        .ble_connected = false,
        .ble_advertising = true,
        .sent_count = 0,
        .last_action = APP_CLICKER_ACTION_NONE,
    };
}

/* The bridge ABI has no caller context. Keep only its owned opaque handle here. */
static struct {
    app_clicker_handle_t controller;
} backend;

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    return app_clicker_create(ui, preview_status, NULL, &backend.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    app_clicker_status_t snapshot;
    if (app_clicker_read(backend.controller, &snapshot) == ESP_GSP_OK) {
        fprintf(stderr, "clicker_backend: connected=%d sent=%u last=%d\n",
                (int)snapshot.ble_connected, (unsigned)snapshot.sent_count,
                (int)snapshot.last_action);
    }
    /* The bridge calls deinit after poll exits; no callbacks can use the state. */
    const esp_gsp_err_t err = app_clicker_destroy(&backend.controller);
    if (err != ESP_GSP_OK) {
        fprintf(stderr, "clicker_backend: cleanup failed (%d)\n", err);
    }
}
