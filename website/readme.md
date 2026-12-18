# Mosaico 蓝牙提词翻页器

![Mosaico 蓝牙提词翻页器](cover.png)

**Mosaico BLE Clicker** 把 ESP-Mosaico 变成一个 **BLE HID 鼠标**（设备名 `Mosaico Clicker`），
让手机上的提词 App 拥有实体翻页按键。配对手机后，轻触屏幕上的大按键即可切换上一句/下一句，
按住「连滚」可连续下翻，每次发送都伴随一次振动反馈。

适用于雷鸟 iO 等 AI 眼镜的提词场景：手机 App 驱动提词页并响应鼠标滚轮，Mosaico 只与**手机**连接，
不触碰眼镜的私有蓝牙链路。

## 功能特点

- **上下两个大按键**（440×138）：「▲ 上一句」与「▼ 下一句」，位置对应翻页方向，触控面积大、易点准
- **底部小「连滚」键**（120×40）：按住立即下滚 1 次，随后每 150 ms 向下滚 1 次，松手即停；尺寸缩小且独立居中，减少误触
- **振动反馈**：每次滚轮报告发送成功触发马达脉冲
- **480×480 中文状态屏**：实时显示蓝牙状态（启动中/广播中/已连接）、最近动作、已发送次数
- **BLE-only HID 鼠标**：Just Works 配对，无需输入配对码；已配对手机断开后会自动重新广播
- **无需额外手机 App**：系统自带蓝牙 HID 鼠标驱动即可工作

## 屏幕操作

| 屏幕按键 | 手势 | 发送 | 效果 |
|---|---|---|---|
| 「上一句」（上方，黑色大按钮） | 轻触 | 滚轮向上 1 tick | 上一句 |
| 「下一句」（下方，橙色大按钮） | 轻触 | 滚轮向下 1 tick | 下一句 |
| 「连滚」（底部居中，浅色小胶囊） | 按住 | 立即滚轮向下 1 tick，随后每 150 ms 向下 1 tick；松开或取消即停 | 连续下翻 |
| 每次发送成功 | — | 振动马达（GPIO8）脉冲 | 触觉确认 |

未连接手机时按键不会发送数据；机身 AI 键（GPIO7）不参与翻页。

## 使用步骤

1. 在手机蓝牙设置中搜索并配对 **Mosaico Clicker**（Just Works，无需配对码）。
2. 屏幕状态变为 **已连接**（绿点）后，打开提词 App 的提词页面。
3. 轻触屏幕上的「上一句」/「下一句」翻页，或按住底部「连滚」连续下翻。
4. 若手机删除了配对，设备断开后会自动重新广播；在蓝牙设置中重新连接即可。

![设备界面截图](screen.png)

界面：顶部为紧凑状态区（状态、最近动作、次数），中间为上下两个大翻页键，底部为小「连滚」键和一行提示。

## 硬件与实现

- 平台：ESP-Mosaico（ESP32-S31，16 MB Flash，480×480 LCD + CST9220 电容触摸，振动马达）
- 协议：Bluedroid + `esp_hid` BLE-only HID 鼠标（4 字节报告：buttons、X、Y、wheel）
- 界面：ESP-GSP 场景（`components/app_clicker/ui/main.json`），中文使用 Noto Sans SC 字体
- 系统：ESP-IDF 6.2（固定 esp-mosaico-vibe 工作区版本）

## 安装

本项目是 [esp-mosaico-vibe](https://github.com/esp-mosaico/esp-mosaico-vibe) 工作区下的应用工程，
位于 `projects/ble_clicker`：

1. 克隆并初始化 ESP-Mosaico 工作区（参见工作区 README）；
2. 将本项目放到工作区的 `projects/ble_clicker` 目录；
3. 按照下方命令构建并通过 ESP-Iris 安装到设备（设备需处于 Vibe Mode / 应用安装模式）。

```powershell
# 工作区根目录，已激活固定 ESP-IDF 6.2 环境（Windows 下 BT Kconfig 需关闭 configdep）
idf.py --no-configdep -C projects/ble_clicker build
python mosaico.py iris system-update --project projects/ble_clicker
```

也可以通过 **Mosaico Ideas** 直接下载安装本应用（需设备已进入 Vibe Mode 且可联网）。

## 工程结构

| 路径 | 职责 |
|---|---|
| `main/main.c` | 设备启动、显示/GSP、触控按键命令队列、连滚节奏、马达反馈、BLE 启动顺序 |
| `components/app_clicker/` | GSP 界面控制器：场景事件转命令、100 ms 轮询刷新标签与状态点；`ui/main.json` 为界面场景 |
| `components/app_hid/` | Bluedroid + `esp_hid` BLE-only HID 鼠标：广播、连接、滚轮报告、Just Works 绑定 |
| `components/app_display/` | BSP 显示/触摸初始化（CST9220 电容触摸） |

## 许可

代码采用 Apache License 2.0（许可证全文见源码仓库根目录 `LICENSE`）。界面中文使用 `NotoSansSC-Regular.ttf`
（SIL Open Font License 1.1，许可证见源码仓库 `components/app_clicker/ui/fonts/OFL-NotoSansSC.txt`），
品牌字与数字使用 DejaVu Sans（Bitstream Vera / DejaVu 许可）。

ESP-Mosaico 及 esp-mosaico-vibe 工作区相关组件遵循其各自的上游许可。
