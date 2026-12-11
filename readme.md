# esp32-motor

**ESP32-C3 单轴速率控制器：24 V 555 减速电机 + IBT-2 / BTS7960 + 单路 20 kHz PWM。**

它把上位机算出的 **SPM（每分钟冲程数）** 变成占空比，驱动曲柄/滑块做往复运动。  
不做 TCode、不做位置闭环、不做多轴；只把“节奏/强度”这一件事做稳。

```text
网页上位机（Cloudflare Pages）
        │  BLE / WiFi WebSocket / USB CDC
        ▼
ESP32-C3 ──20 kHz PWM──► IBT-2 / BTS7960 ──► 24 V 555 减速电机 ──► 曲柄/滑块
```

> 这是一个 DIY / Beta 项目。默认 180 SPM 是标称值，**必须按你的电机、负载、电源实测校准**，不要直接带载满速。

---

## 这个仓库是什么

| 仓库 | 内容 | 部署 |
|---|---|---|
| **esp32-motor**（本仓库） | ESP32-C3 固件、PlatformIO 工程、预编译固件、LCEDA PCB 工程 | 不部署，烧录到设备 |
| **[esp32-motor-web](https://github.com/your-name/esp32-motor-web)** | 网页上位机：脚本播放、波形控制、波形编辑、手动测试、公网远程控制 | Cloudflare Pages / 静态托管 |

上位机 UI 品牌名是 **motor-controler**；设备 BLE 广播名仍然是 **`TC-Rate-XXXX`**（历史原因，固件没有改名）。

---

## 功能

- **单路 PWM**：GPIO4 → IBT-2 `RPWM`，20 kHz，10-bit（C3 在 20 kHz 下 11-bit 会被 LEDC 拒绝）。
- **速率控制**：目标 SPM → 斜坡 → SPM/占空比标定表 → PWM。
- **BLE 双 profile**
  - 自定义服务：`TC-Rate-XXXX`，给网页上位机用。
  - Lovense 兼容：`LVS-Lush3`，给 xToys / Intiface 用。
- **USB CDC**：换行文本协议，网页 Web Serial / 串口助手可直连。
- **WiFi STA only**：由上位机配置 SSID/密码并存入 NVS；WebSocket `:81`；**不发射 AP**。
- **传输仲裁**：BLE / USB 谁先连上谁独占运动通道；WiFi 只关闭 WebSocket 服务器，STA 关联保持。
- **安全**：命令超时、急停锁存、30 min 连续运行冷却、5 s 任务看门狗、断连停机。

**不做：**

- 不解析 Funscript / CSV / TCode。
- 不做位置闭环（没有编码器）。
- 不做 FOC / 电流环 / 温控（硬件没有这些传感器）。
- 不实现 Buttplug 协议（Buttplug/Intiface 是主机侧协议栈；设备侧模拟 Lovense 即可）。

---

## 仓库结构

```
esp32-motor/
├── firmware/
│   ├── release-firmware/     # 主固件（PlatformIO）
│   │   ├── include/          # config.h / types.h
│   │   ├── src/              # BLE / WiFi / USB / 速率 / PWM / 安全
│   │   ├── prebuilt/         # 预编译 bootloader/partitions/firmware
│   │   └── README.md         # 固件详细说明
│   └── ble_motor_test/       # 早期 BLE 测试固件（仅参考，不是主固件）
├── pcb/
│   ├── ProPrj_555motor_2026-12-11.epro2
│   └── readme.txt            # 立创 EDA 专业版工程
└── readme.md
```

---

## 硬件

### BOM（参考）

| 件 | 型号/规格 | 说明 |
|---|---|---|
| 主控 | ESP32-C3 SuperMini / DevKitM-1 | 单核 RISC-V，BLE + WiFi |
| 驱动 | IBT-2 / BTS7960 双半桥 | 6–27 V，43 A 标称，PWM ≤25 kHz |
| 电机 | 24 V 555 减速电机 | 具体减速比/转速按你的机构 |
| 电源 | 24 V，≥5 A | 堵转 5–8 A，建议留余量 |
| 母线电容 | 2200 µF / 50 V + 100 nF | 靠近 IBT-2，不能省 |
| 保险丝 | 5 A 慢熔 | 短路/堵转兜底 |
| PTC | 4 A / 30 V | 电机线串联，建议保留 |
| 下拉 | 10 kΩ，RPWM → GND | 复位/下载时电机不转 |

### 接线

| ESP32-C3 | IBT-2 / BTS7960 | 说明 |
|---|---|---|
| `GPIO4` | `RPWM` | 20 kHz PWM |
| `GND` | `LPWM` | 单方向，固定低 |
| `3V3` | `VCC` / `R_EN` / `L_EN` | VCC=3.3 V 时 74AHC244 阈值兼容 |
| `GND` | `GND` | 共地 |
| — | `B+` / `B-` | 24 V 电源 |
| — | `M+` / `M-` | 电机；串 PTC |

> 24 V 电源锁在 24.0 V（≤26 V）；BTS7960 上限 27 V，余量很小。

> **注意**：`RPWM` 必须加 10 kΩ 下拉；`LPWM` 接地表示单向，不要接 3.3V。  
> 没有正反转；曲柄机构只需要一个方向。

---

## 快速开始

### 1. 编译烧录

```bash
# 安装 PlatformIO
python -m pip install platformio

# 编译
pio run -d firmware/release-firmware

# 烧录（USB 接 C3）
pio run -d firmware/release-firmware -t upload
```

- 开发板环境：`esp32c3`，4 MB Flash。
- 依赖：`NimBLE-Arduino@1.4.3`、`WebSockets@2.6.1`。
- 预编译固件：[`firmware/release-firmware/prebuilt/`](firmware/release-firmware/prebuilt/README.md)。

如果 COM 口打不开 / 设备崩溃循环：

1. 拔 USB
2. **按住 BOOT（GPIO9）**
3. 插 USB
4. 松开 BOOT
5. 再执行 `pio run ... -t upload`

### 2. 连接方式

| 方式 | 地址/名称 | 适合 |
|---|---|---|
| BLE 自定义 | `TC-Rate-XXXX` | 网页上位机 |
| BLE Lovense | `LVS-Lush3` | xToys / Intiface |
| USB CDC | 115200，换行文本 | 网页 Web Serial / 串口助手 |
| WiFi | `ws://<设备IP>:81/` 或 `ws://tcrate.local:81/` | 同一局域网 |

- BLE 广播名默认每 3 s 在 `TC-Rate-XXXX` / `LVS-Lush3` 之间轮换；`M0/M1/M2` 可锁定。
- WiFi 为 STA only，**不开 AP**；设备 IP 从路由器 DHCP 获取，连 BLE/USB 后发 `?` 可看 IP。

### 3. WiFi 与安全配置（上位机同步）

固件不再硬编码 WiFi。首次使用：

1. USB/BLE 连接设备。
2. 上位机「连接/配置 → 安全强度」填 SSID、密码、最大 SPM、最大安全强度、死区。
3. 点 **同步到下位机**。

设备写入 NVS：

- 只改安全参数：立即生效，不重启。
- 改了 WiFi：返回 `OK CFG,reboot=1`，设备重启后加入新网络；网页会提示重启。
- 没有 WiFi 凭据时设备保持 WiFi 关闭，BLE/USB 仍可用。
- BLE + WiFi 共存必须 `WiFi.setSleep(true)`，否则 ESP-IDF 会 abort。

安全映射在固件执行，Lovense / Intiface 也走同一套保护：

```
0 → 0
x > 0 → 死区 + (最大安全强度 - 死区) × x
```

---

## 文本协议

USB CDC、WiFi WebSocket、BLE 自定义服务共用一套换行文本协议。

| 命令 | 示例 | 语义 | 响应 |
|---|---|---|---|
| `R<spm>[,<ramp_ms>]` | `R90` / `R90,400` | 目标 SPM，固件再按安全上限限幅 | 通常无；超限回 `LIM <max>` |
| `N<0-1000>` | `N800` | 归一化强度，固件计算死区/安全强度/最大 SPM | 通常无 |
| `S` | `S` | 受控降到 0 | `OK` |
| `H` | `H` | 立即 0（刹车） | `OK` |
| `P` | `P` | 心跳 | `PONG <millis>` |
| `C` | `C` | 能力 | `CAPS max,min,ramp,fw,...` |
| `I` | `I` | 设备信息 | `INFO ...` |
| `E` | `E` | 急停并锁存 | `OK` |
| `X` | `X` | 解除急停 | `OK` |
| `T<0-100>[,<s>]` | `T100,30` | 直接占空比测试，默认 10 s，最长 60 s | `OK <s>` |
| `A/D/Z` | `A180` / `D800` / `Z100` | 保存最大 SPM / 最大安全强度 / 死区 | `OK` |
| `W/U` | `W...` / `U...` | 保存 WiFi SSID/密码（UTF-8 base64） | `OK` |
| `K` | `K` | 应用配置；WiFi 变化则重启 | `OK CFG,reboot=0/1` |
| `M<0/1/2>` | `M2` | 广播身份：自动 / TC-Rate / Lovense | `OK` |
| `?` | `?` | 状态 | `STATUS ...` |

- 速率命令不回 `OK`（20 Hz 下发，回了会刷屏）。
- `R` 超过 `max` 会回 `LIM`。
- 自定义协议 2 s 没命令自动降速到 0；Lovense 主机没有心跳，断连才停。

---

## 速率与标定（必读）

默认值（`include/config.h`）：

```c
#define DEFAULT_MAX_SPM 180.0f
```

默认标定表（`src/rate_governor.cpp`）：

| SPM | 18 | 45 | 90 | 135 | 180 |
|---|---|---|---|---|---|
| 占空比 | 10% | 25% | 50% | 75% | 100% |

### 测你的最大 SPM

1. 机器固定，装正常负载。
2. 发 `T100,30`，数 30 秒完整“出-回”次数。
3. `SPM = 次数 ÷ 30 × 60`。
4. 再测 `T80,30`、`T60,30`，记录声音、温升、堵转。
5. 找到能连续跑 2–3 分钟的最高档；`DEFAULT_MAX_SPM` 填它的 **90%**。
6. 把实测点填回 `CAL_SPM[] / CAL_PCT[]`，重新编译。

> 不要数单程；数单程会把 SPM 算成 2 倍。  
> 180 SPM = 3 个完整来回/秒 = 曲柄 180 rpm；带载通常会低于标称。

---

## 网页上位机

仓库：**[esp32-motor-web](https://github.com/your-name/esp32-motor-web)**（把 `your-name` 换成你的 GitHub 用户名）

页面：

- 脚本播放器：选文件夹，自动配对媒体与脚本（mp4/mkv/mp3/wav/flac + funscript/csv）。
- 波形控制器：选波形、调强度、试听/循环。
- 波形编辑器：画波形、保存 localStorage、导入导出 JSON。
- 手动测试：直接给目标 SPM，带安全上限、停止/急停。

连接、最大 SPM、最大安全强度、低速死区都在播放器/波形页右上角的浮窗里。

部署 Cloudflare Pages：

- 构建命令：留空
- 输出目录：仓库根目录
- 无需后端

---

## 安全

- 24 V 电源必须带保险丝；电机线建议串 PTC。
- 必须保留**物理断电开关**；软件急停不是安全认证。
- 上电 PWM=0；`RPWM` 硬件下拉。
- 连续运行 30 min 会进入 5 min 冷却。
- 不要无人值守满速运行。
- 没有编码器/电流/温度传感器；堵转/过热只能靠 PTC、保险丝、BTS7960 自身保护 + 运行时间限制。

---

## 已知限制

- 单轴、无正反转；不支持多轴和位置闭环。
- 20 kHz 下实际 10-bit；11-bit 在当前 Arduino 2.x / C3 配置下会被 LEDC 拒绝。
- WiFi + BLE 共存时 WiFi 延迟会变高（modem sleep）。
- Lovense 仿真是“尽量兼容”，不同 Intiface/xToys 版本可能需要调整 `DeviceType` 或服务代际。
- 180 SPM 是标称值；实际以你的电机/负载标定为准。

---

## 故障排查

| 现象 | 处理 |
|---|---|
| 上传报 `Could not open COM` / `Write timeout` | 按住 BOOT 再插 USB，进下载模式后重试 |
| 日志 `requested frequency and duty resolution...` | 20 kHz 11-bit 不可用，固件已回退 10-bit |
| WiFi + BLE 一起跑就 abort | 确认 `WiFi.setSleep(true)`，不要关 modem sleep |
| `CAPS` 显示 180 但实际很慢 | 标定表不准/负载重，按上面流程重测 |
| Intiface/xToys 找不到 | 确认广播 `LVS-Lush3`；用 nRF Connect 抓 `DeviceType;` 响应 |
| 网页 BLE 搜不到 | 设备广播在 `TC-Rate` / `LVS-` 之间轮换；等 3 s 或发 `M1` 锁定 |

---

## 测试状态

| 项目 | 状态 |
|---|---|
| PlatformIO 编译 | ✅ |
| USB CDC 基础协议 | ✅ |
| BLE 自定义服务 / Lovense 基础命令 | ✅ 已联调 |
| WiFi STA + 180 SPM 带载 | ⚠️ 请按你的网络/电机复测 |
| 网页上位机 | ✅ 独立仓库 |

> 首次使用请先空载、低速验证，再逐步带载；不要直接满速。

---

## 贡献

欢迎 issue / PR：

- 说明开发板、驱动型号、电机参数、固件版本。
- 附 `?` 的 `STATUS`、`C` 的 `CAPS`、相关日志。
- 脚本/媒体样本请只提供最小复现片段，不要上传受版权保护的内容。

---

## License

本仓库暂未附带 `LICENSE` 文件。发布前请选择并添加许可证（建议 MIT）；在添加前默认保留所有权利。

---

## 相关项目

- 网页上位机：[esp32-motor-web](https://github.com/your-name/esp32-motor-web)
- 固件详细说明：[firmware/release-firmware/README.md](firmware/release-firmware/README.md)
- Lovense 协议参考：[Buttplug Lovense docs](https://github.com/buttplugio/docs.buttplug.io/blob/master/stpihkal/protocols/lovense/index.md)
