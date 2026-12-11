# TC-Rate 固件（ESP32-C3 / PlatformIO）

> 类型：下位机固件（PlatformIO 工程，不使用 Arduino IDE）  
> 目标：把 Funscript / CSV / 波形上位机算出的“速率”变成 20 kHz PWM，驱动 555 减速电机 + IBT-2（BTS7960）。

---

## 1. 它做什么、不做什么

**做：**

- BLE 双 profile：自家 `TC-Rate` 自定义服务 + Lovense 兼容服务（xToys / Intiface）。
- USB CDC 文本协议（Web Serial 可用）。
- WiFi **STA only**，凭据由上位机配置并存入 NVS，不发射 AP；WebSocket `:81`。
- 速率闭环：目标 SPM → 斜坡 → SPM/占空比标定表 → 20 kHz PWM。
- 安全：命令超时、急停锁存、30 min 连续运行冷却、5 s 任务看门狗、断连停机。
- 传输仲裁：BLE / USB 谁先连上谁独占运动通道；WiFi 只关闭 WebSocket 服务器，STA 关联保持（避免 C3 关 WiFi 崩溃）。

**不做：**

- 不解析 Funscript / CSV / TCode。
- 不做位置闭环（没有编码器）。
- 不做 FOC / 电流环 / 温控（硬件没有这些传感器）。
- 不实现 Buttplug 协议（Buttplug/Intiface 是主机侧协议栈；设备侧模拟 Lovense 即可）。

---

## 2. 硬件与接线（现有定型硬件）

| ESP32-C3 | IBT-2 / BTS7960 | 说明 |
|---|---|---|
| `GPIO4` | `RPWM` | 20 kHz PWM，LEDC |
| `GND` | `LPWM` | 单方向，固定低 |
| `3V3` | `VCC` / `R_EN` / `L_EN` | VCC=3.3 V 时 74AHC244 阈值兼容 |
| `GND` | `GND` | 共地 |
| — | `B+` / `B-` | 24 V 电源，并 2200 µF + 100 nF |
| — | `M+` / `M-` | 电机；建议串 PTC + 保险丝 |

- `RPWM` 对 GND 加 10 kΩ 下拉：复位/下载时电机不转。
- `LPWM` 接地：只能单向旋转，正好对应曲柄机构。
- 没有编码器/电流/温度传感器；所有速率都是**开环标称值**。

---

## 3. 编译与烧录

```bash
# 安装 PlatformIO（任选其一）
python -m pip install platformio

# 编译
pio run -d firmware/release-firmware

# 烧录（USB 接 C3 的 USB 口）
pio run -d firmware/release-firmware -t upload

# 看 UART0 调试日志（可选，GPIO21 TX / GPIO20 RX，115200）
pio device monitor -d firmware/release-firmware -b 115200
```

> 工程固定 `espressif32@6.12.0` + `NimBLE-Arduino@1.4.3` + `WebSockets@2.6.1`。  
> 不要随手升级到 Arduino 3.x / NimBLE 2.x，API 和分区会变。

编译结果（参考）：Flash ≈ 78%，RAM ≈ 14%。

---

## 4. 串口 / USB / WiFi 文本协议

USB CDC 与 WebSocket 使用同一套换行文本协议；BLE 自定义服务同理。  
**速率命令不回 `OK`**（20 Hz 下发，回了会刷屏）；只有限幅/错误才回。

| 命令 | 示例 | 语义 | 响应 |
|---|---|---|---|
| `R<spm>[,<ramp_ms>]` | `R60` / `R60,300` | 目标 SPM，ramp 毫秒；固件再按最大安全强度限幅 | 通常无；超限回 `LIM <max>` |
| `N<0-1000>` | `N800` | 归一化强度 0–1000，固件按死区/最大安全强度/最大 SPM 计算 | 通常无 |
| `S` | `S` | 受控降到 0 | `OK` |
| `H` | `H` | 立即 0（刹车） | `OK` |
| `P` | `P` | 心跳 | `PONG <millis>` |
| `C` | `C` | 能力 | BLE：`CAPS max,min,ramp`；USB/WiFi 带固件/协议 |
| `I` | `I` | 设备信息 | `INFO ...` |
| `E` | `E` | 急停并锁存 | `OK` |
| `X` | `X` | 解除急停/过热 | `OK` |
| `T<0-100>[,<s>]` | `T50` / `T100,30` | 直接占空比测试，默认 10 s，最长 60 s（标定用） | `OK <s>` |
| `M<0/1/2>` | `M2` | 广播身份：0 自动 / 1 TC-Rate / 2 Lovense | `OK` |
| `A<maxSpm>` | `A180` | 保存最大 SPM | `OK` |
| `D<permille>` | `D800` | 保存最大安全强度（千分比） | `OK` |
| `Z<permille>` | `Z100` | 保存低速死区（千分比） | `OK` |
| `W<base64>` | `W...` | 保存 WiFi SSID（UTF-8 base64） | `OK` |
| `U<base64>` | `U...` | 保存 WiFi 密码（UTF-8 base64） | `OK` |
| `K` | `K` | 应用配置；WiFi 变化时重启 | `OK CFG,reboot=0/1` |
| `?` | `?` | 状态 | `STATUS ...` |

**错误码**：`ERR 1` 未知命令；`ERR 2` 参数错误；`ERR 4` 过热冷却；`ERR 5` 急停锁存。

### 心跳与超时

- 上位机每 1 s 发 `P`。
- 自定义协议：2 s 没命令 → 自动降速到 0。
- **Lovense 例外**：Lovense 主机没有心跳，最后一条 `Vibrate:` 会一直保持；断连才停。
- USB：3 s 没数据 → 释放 USB，重新开放 BLE/WiFi。

---

## 5. BLE：两个广播名

固件同时注册两个 GATT 服务，但同一时刻只广播一个名字：

| 模式 | 广播名 | 主要使用者 |
|---|---|---|
| 自定义 | `TC-Rate-XXXX` | 本仓库 Web 上位机 |
| Lovense | `LVS-Lush3` | xToys、Intiface/Buttplug |

- 默认 `AUTO`：未连接时每 3 s 在两个名字之间轮换。Web 上位机同时过滤两个前缀，所以哪一轮都能看到。
- 如果附近有真实 Lovense 设备，Web Bluetooth 选择列表里可能同时出现；选 `TC-Rate-XXXX` 或本项目对应的 `LVS-Lush3`（真实 Lush 名字通常带不同后缀）。
- `M1` 锁定 `TC-Rate`，`M2` 锁定 `LVS-Lush3`，`M0` 恢复轮换。
- 两个服务都始终存在，连接后都能发现。

### 自定义服务 UUID

| 用途 | UUID |
|---|---|
| Service | `5f1b0001-7a3c-4d2e-9b6f-1a2b3c4d5e6f` |
| RX（写） | `5f1b0002-7a3c-4d2e-9b6f-1a2b3c4d5e6f` |
| TX（通知） | `5f1b0003-7a3c-4d2e-9b6f-1a2b3c4d5e6f` |
| CAPS（读） | `5f1b0004-7a3c-4d2e-9b6f-1a2b3c4d5e6f` |

### Lovense 兼容服务

| 用途 | UUID / 值 |
|---|---|
| Service | `0000fff0-0000-1000-8000-00805f9b34fb` |
| RX（notify） | `0000fff1-...` |
| TX（write） | `0000fff2-...` |
| `DeviceType;` | `S:10:<12位MAC>;`（Lush 型号） |
| `Battery;` | `100;` |
| `Status:1;` | `2;` |
| `Vibrate:0-20;` | `OK;`，0=停，20=上限 |
| `PowerOff;` | `OK;`，停机 |

> Lovense 仿真是“尽量兼容”，不是官方认证。不同 Intiface/xToys 版本可能要求不同的型号字母或服务代际；用 nRF Connect 抓包后按需调整。

---

## 6. WiFi

- 凭据由上位机同步，保存在 NVS；仓库不含任何真实 SSID/密码。
- 上电从 NVS 读取 SSID/密码；没有凭据时 WiFi 保持关闭，BLE/USB 仍可用。
- 首次使用：BLE/USB 连接 → 上位机填 WiFi + 安全参数 → 同步；设备重启后加入局域网。
- `WiFi.mode(WIFI_STA); WiFi.begin(...)`，**不会开 AP**。
- **BLE + WiFi 共存必须开 modem sleep**：`WiFi.setSleep(true)`。关掉会触发 `Should enable WiFi modem sleep when both WiFi and Bluetooth are enabled` 并 abort。
- 设备从路由器 DHCP 获取 IP；WebSocket：`ws://<设备IP>:81/`，或试 `ws://tcrate.local:81/`。
- 设备 IP 可在路由器后台查，或连接 BLE/USB 后发 `?` 看 `STATUS` 里的 IP。
- mDNS：`tcrate.local`。

> 浏览器页面如果是 `https://`，连 `ws://` 会被 mixed content 拦截。用本地静态服务（`http://127.0.0.1`）打开页面即可。

---

## 7. 速率与标定（重要）

当前 `rate_governor.cpp` 里的表是**保守默认值**，不是你的电机实测值：

| SPM | 10 | 20 | 30 | 45 | 60 | 75 | 90 |
|---|---|---|---|---|---|---|---|
| 占空比 | 8% | 17% | 27% | 42% | 57% | 74% | 92% |

### 测“最大 SPM”的方法

完整版见 **[docs/最大SPM测试方案.md](../../docs/最大SPM测试方案.md)**。

1. 机器固定好，装正常负载（或空载先测一遍）。
2. 用 USB/WiFi 发 `T40,30`，数 30 s 内完整“出-回”循环次数；`SPM = 次数 ÷ 30 × 60`。
3. 依次测 `T60,30`、`T80,30`、`T100,30`，记录 SPM、噪声、温升、是否堵转。
4. 再测最低能稳定运行的占空比（从 `T10` 往上加）。
5. 找到能连续跑 2–3 分钟的最高档；`DEFAULT_MAX_SPM` 填它的 **90%**（留余量）。
6. 把实测点填回 `CAL_SPM[] / CAL_PCT[]`，重新编译。

> `T` 会绕过软限幅，最长 60 s；不要长期 100% 跑。

### 开环误差

没有编码器，负载/温度/电压变化都会让实际 SPM 偏离标称值。验收按“强度一致性”，不要按“精确转速”。

---

## 8. 安全

- 上电 PWM=0；`RPWM` 硬件下拉。
- 自定义协议 2 s 超时降速；Lovense 断连停。
- `E` 急停锁存，`X` 解除；断电也会清除。
- 连续运行 30 min → 降速并进入 5 min 冷却；冷却后自动恢复。
- 5 s 任务看门狗，复位后 PWM=0。
- 软件急停不是安全认证；**必须保留 24 V 物理开关/保险丝/PTC**。

---

## 9. 实测记录（2026-12-11，COM11 / BLE）

| 项 | 结果 |
|---|---|
| 编译 | 成功，Flash ≈78%，RAM ≈14.4% |
| USB CDC | 上一版 90 SPM 已验证 `PONG/CAPS/STATUS`；180 SPM + STA-only 版本待复测（设备曾崩溃，需手动 BOOT 重烧） |
| BLE 自定义 | 已验证 `TC-Rate-969C` 广播、CAPS、PONG、INFO（90 SPM 版本）；180 版本同 BLE 代码 |
| BLE Lovense | 已验证 `LVS-Lush3`、`DeviceType/Battery/Status/Vibrate:0/PowerOff` 响应（90 SPM 版本） |
| WiFi STA | 待复测：首次通过 BLE/USB 同步 WiFi 后重启，用 `?` 看 IP |
| PWM | `STATUS` 显示 `pwm10`；20 kHz 下 11-bit 被 LEDC 拒绝，实际 10-bit |

> BLE/USB 接管时只关闭 WebSocket 服务器，STA 关联保持；不会再调用 `WiFi.mode(WIFI_OFF)`，避免 C3 在 WiFi 关联/断开过程中 abort。

## 10. 已知限制

- WiFi STA 常驻；同一时刻只接受一个 WebSocket 上位机，BLE/USB 激活时 WS 服务器关闭。
- Web Bluetooth 只支持 Chromium；iOS 只能走 WiFi。
- 速率是开环标称值；最大 SPM 未知，必须先测。
- 实测：ESP32-C3 + Arduino 2.x 在 20 kHz 下 **LEDC 拒绝 11-bit**（日志 `requested frequency and duty resolution can not be...`），固件实际使用 **10-bit**（1024 级）。`STATUS` 末尾会带 `pwm10`，`INFO` 也有 `pwm=`。
- 理论上 80 MHz / 20 kHz = 4000 计数，但当前核心/时钟配置下 11-bit 不可用；如果要 11-bit，需要改时钟源/换 Arduino 3.x 后重测，不要只看公式。
- 10-bit 的实际线性度/最小步进仍需示波器 + 机构实测。
- Lovense 仿真需要按目标主机实测；`DeviceType` 型号字母、服务代际可能需调整。
- `Serial0` 调试口在 SuperMini 上不一定引出，可只用 USB。

---

## 11. 目录

```
release-firmware/
├── platformio.ini
├── include/
│   ├── config.h
│   └── types.h
├── src/
│   ├── main.cpp
│   ├── ble_link.*
│   ├── wifi_link.*
│   ├── usb_link.*
│   ├── transport_arbiter.*
│   ├── rate_governor.*
│   ├── pwm_out.*
│   ├── protocol.*
│   └── storage.*
└── README.md
```
