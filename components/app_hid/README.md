# app_hid

BLE-only HOGP 鼠标（Bluedroid + `esp_hid`），对外接口见 `include/app_hid.h`。
`src/esp_hid_gap.c/.h` 来自 ESP-IDF 7b9cc1a 的 `examples/bluetooth/esp_hid_device`，
仅把配对安全参数改为 `ESP_LE_AUTH_REQ_SC_BOND` + `ESP_IO_CAP_NONE`（Just Works 绑定）。
`app_hid.c` 提供 `ble_hid_task_start_up()` 空实现以满足 GAP 源码链接需求。

- `app_hid_start()` 须在 `nvs_flash_init()` 之后由启动任务调用一次。
- `app_hid_scroll(direction, steps)` 只应在 `app_hid_connected()` 为真时产生效果；
  否则返回 `ESP_ERR_INVALID_STATE`。发送任务会阻塞约 `steps * 18 ms`，勿在 UI 回调调用。
- 状态用 C11 原子量发布，可在任意任务读取。
