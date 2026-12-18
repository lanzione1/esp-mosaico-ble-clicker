# Mosaico Clicker (ble_clicker)

> 项目仓库：<https://github.com/lanzione1/esp-mosaico-ble-clicker> · ESP-Mosaico Ideas 中心软件

ESP-Mosaico 作为一个 **BLE HID 鼠标**（设备名 `Mosaico Clicker`），通过屏幕上的两个上下大触控按键和一个小的「连滚」键翻页提词器：
配对手机后，轻触「上一句」/「下一句」上下翻句，按住「连滚」连续向下滚动。
屏幕（480×480 GSP 界面，中文）实时显示 BLE 状态、最近动作和已发送次数，每次发送伴随振动反馈。

![Mosaico 蓝牙提词翻页器](website/cover.png)

适用场景：雷鸟 iO 等 AI 眼镜的提词页由手机 App 驱动，手机已能响应鼠标滚轮（已验证）；
本应用只连**手机**，不碰眼镜的私有 BLE 链路。

## 操作

| 屏幕按键 | 事件 | 发送 | 效果 |
|---|---|---|---|
| 「上一句」（上方，黑色大按钮 440×138） | `click` | 滚轮向上 1 tick | 上一句 |
| 「下一句」（下方，橙色大按钮 440×138） | `click` | 滚轮向下 1 tick | 下一句 |
| 「连滚」（底部居中，浅色小胶囊 120×40） | `press` / `release` / `cancel` | 按下立即滚 1 次，随后每 150 ms 向下 1 tick，松开或取消即停 | 连续下滚 |
| 每次发送成功 | — | 振动马达（GPIO8）脉冲 | 触觉确认 |

机身 AI 键（GPIO7）不再参与翻页，避免误触。

## 界面（中文）

![设备界面截图](website/screen.png)

- 布局：顶部紧凑信息区（高 74px），中间上下两个大翻页按钮，底部居中小「连滚」键和单行小字提示
- 状态：`启动中` / `广播中` / `已连接`，左侧圆点灰=等待广播、绿=已连接
- 最近动作：`无` / `下一句` / `上一句` / `连滚`
- 次数：成功发送的滚轮报告数（按 1000 取模）
- 字体：中文用 `NotoSansSC-Regular.ttf`（SIL OFL，随工程附带），品牌字与数字用 DejaVu Sans Bold

## 使用

1. 手机蓝牙设置里搜索并配对 **Mosaico Clicker**（无需输入配对码，Just Works）。
2. 屏幕状态变为 `已连接` 后，打开雷鸟 App 提词页。
3. 轻触屏幕上的「上一句」/「下一句」翻页，或按住「连滚」连续下翻；未连接时按键不会发送。

## 工程结构

| 路径 | 职责 |
|---|---|
| `main/main.c` | 设备启动、显示/GSP、触控按键命令队列、连滚节奏、马达反馈、BLE 启动顺序 |
| `components/app_clicker` | GSP 界面控制器：场景事件转命令、100 ms 轮询刷新标签与状态点（PC 预览复用） |
| `components/app_hid` | Bluedroid + `esp_hid` BLE-only HID 鼠标：广播、连接、滚轮报告（含官方 GAP 代码） |
| `components/app_display` | BSP 显示/触摸初始化（CST9220 电容触摸） |

## 安装为工作区应用

本项目是 [esp-mosaico-vibe](https://github.com/esp-mosaico/esp-mosaico-vibe) 工作区下的应用工程，需要放在工作区的
`projects/ble_clicker` 目录中构建（项目的 CMake 通过相对路径引用工作区 `submodule/` 内的 BSP、ESP-Iris 与 utils）：

```powershell
git clone https://github.com/esp-mosaico/esp-mosaico-vibe.git
cd esp-mosaico-vibe
git submodule update --init --recursive
git clone <本仓库地址> projects/ble_clicker
```

也可以直接在设备的 **Mosaico Ideas** 中搜索并下载本应用（需设备在 Vibe Mode 且可联网）。

## 构建与安装

在已激活固定 ESP-IDF 6.2 环境的工作区根目录执行：

```powershell
# 本机 Windows 注意：BT Kconfig 会生成保留名路径 aux.cdep，必须关闭 configdep
idf.py --no-configdep -C projects/ble_clicker -D IDF_TARGET=esp32s31 build
python mosaico.py iris system-update --project projects/ble_clicker
```

不要用直接 `idf.py flash` 覆盖；`system-update` 通过 ESP-Iris 安装应用并保留 Vibe Mode 与 Recovery。
日志用 `python mosaico.py iris logs --project projects/ble_clicker` 查看，截图用 `iris screenshot`。
PC 预览：`python mosaico.py project sim --project projects/ble_clicker --interactive`
（预览中固定显示广播中，没有真实 BLE）。

## 可调项

- 滚轮方向：`app_hid_scroll()` 调用处 `direction < 0` 为向下；若手机页面方向相反，交换 `clicker_send` 的方向。
- 步长与节奏：`app_hid.c` 的 `HID_WHEEL_MAX_STEPS`、`HID_WHEEL_GAP_MS`；`main.c` 的 `CLICKER_REPEAT_MS`。
- 设备名：`app_hid.c` 的 `HID_DEVICE_NAME`，改后需与界面「蓝牙名称」文案保持一致。
- 界面文案/配色/布局：`components/app_clicker/ui/main.json`；新增运行时文字需同步 `font_charset`。

## 说明

- 协议栈配置在 `sdkconfig.defaults` 末尾：`CONFIG_BT_ENABLED` + Bluedroid + BLE-only + BLE 4.2 features。
- 固件会占用 `main_app` 分区（16 MB Flash，分区表不变，属于新应用安装，用 `system-update`）。
- 配对信息保存在芯片 BLE 绑定中；如手机删除配对，设备断开后会自动重新广播。

## 许可

- 项目代码：[Apache License 2.0](LICENSE)
- 中文界面字体 `NotoSansSC-Regular.ttf`：SIL Open Font License 1.1（见 `components/app_clicker/ui/fonts/OFL-NotoSansSC.txt`）
- DejaVu Sans：Bitstream Vera / DejaVu 许可（见 `components/app_clicker/ui/fonts/LICENSE`）
