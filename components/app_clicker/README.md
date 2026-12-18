# app_clicker

可移植 GSP 界面控制器：场景 `ui/main.json`（screen `clicker`，中文界面）由 GSPC 生成
`bundle_gsp.h`，设备与 PC 预览共用同一实现。

- `app_clicker_create(ui, status_fn, ctx, &handle)` 注册 100 ms 轮询定时器与场景事件回调；
  `status_fn` 在渲染任务上下文读取设备状态（仅读原子量，不得阻塞），为 NULL 时保持 idle。
- 屏幕三个按钮的事件在渲染任务中转换为 `app_clicker_cmd_t`：
  `next_click → NEXT`、`prev_click → PREV`、`hold_start → HOLD_START`、
  `hold_stop → HOLD_STOP`，通过 `app_clicker_set_command_handler()` 注入的回调交给应用，
  回调内只应入队/通知，不得阻塞或直接发 HID。
- 只在文本/状态点发生变化时调用生成的 setter，避免重复重绘。
- `ui/fonts/NotoSansSC-Regular.ttf` 为中文界面字体（SIL OFL，见 `OFL-NotoSansSC.txt`）。
- 设备侧依赖只通过 `status_fn` 与命令回调注入；本组件不依赖 BSP、BLE 或 `main`。
- `host/` 是独立 CMake 的 PC 预览后端（模拟广播中状态，不接命令回调）。
