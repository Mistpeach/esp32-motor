# prebuilt 固件（2026-12-11）

当前版本：180 SPM 标称、安全映射在固件、NVS 配置同步、WiFi STA 凭据由上位机写入、`WiFi.setSleep(true)` 共存、10-bit PWM、BLE 双 profile。

| 文件 | 烧录地址 |
|---|---|
| `bootloader.bin` | `0x0` |
| `partitions.bin` | `0x8000` |
| `firmware.bin` | `0x10000` |

## 如果 COM11 连不上 / 设备崩溃循环

先手动进下载模式：

1. 拔掉 USB。
2. **按住 BOOT**（GPIO9）不放。
3. 插上 USB。
4. 松开 BOOT。
5. 再执行烧录。

## 用 esptool 烧录

```bash
esptool.py --chip esp32c3 --port COM11 --baud 921600 \
  write_flash 0x0 bootloader.bin 0x8000 partitions.bin 0x10000 firmware.bin
```

## 更推荐用 PlatformIO

```bash
pio run -d firmware/release-firmware -t upload
```

> 预编译产物方便快速恢复；改代码后请重新 `pio run`。
