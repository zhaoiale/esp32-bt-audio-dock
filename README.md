# ESP32 蓝牙音频坞

用一块十几块钱的 ESP32 做的蓝牙音乐接收器。手机连上它放歌，声音从 I2S 接 DAC 出来，同时：
- 三段均衡（低频 / 中频 / 高频）
- 512 点 FFT 实时频谱，推给 WS2812 点阵和网页
- BLE 和 WiFi 两套控制接口，手机 App、网页、串口都能调

这个项目是在开源库 [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP)（Apache-2.0）基础上二次开发的，
蓝牙协议栈部分用人家的库，音频输出、EQ、频谱、控制接口都是我自己重写的。改了什么、为什么改，下面写得很清楚。

> 说明：代码在 PlatformIO（esp32dev / Arduino 框架）下编译通过。手头还没凑齐 DAC 和灯板，**实机音频效果还没实测**，这一点不吹。

---

## 1. 先看效果 / 能干什么

| 功能 | 说明 |
|---|---|
| 蓝牙音乐接收 | A2DP Sink，手机搜到 `AudioDock` 直接连，支持自动重连 |
| 音频输出 | I2S 主模式，16bit 立体声，44.1k / 48k 自动跟随手机切换 |
| 三段均衡 | 低频 120Hz 搁架、中频 1kHz 峰值、高频 6kHz 搁架，各 ±12dB |
| 实时频谱 | 自己写的 512 点 radix-2 FFT，16 个对数频段，快起慢落 |
| 灯效 | 8×32 WS2812 点阵，频谱柱状 / VU 两种模式 |
| 网页控制台 | 连热点打开网页，看频谱、调音量 EQ、切歌 |
| BLE 控制 | 自定义 GATT 服务，nRF Connect 可读写 |
| 串口调试 | 一行一条命令，调参不用重新烧录 |

---

## 2. 硬件

| 元件 | 型号 | 说明 |
|---|---|---|
| 主控 | ESP32-WROOM-32 / DevKitC | **必须是原版 ESP32**，S3 / C3 只有 BLE，没有经典蓝牙，跑不了 A2DP |
| DAC / 功放 | PCM5102A、ES9023 或 MAX98357A | I2S 输入，接耳机或小喇叭 |
| 灯板 | WS2812B 8×32 软屏 | 可选，不接也能跑（把 `LED_ENABLED` 改成 0） |

接线（默认引脚，改 `src/Config.h` 即可）：

```
ESP32             DAC / 功放
GPIO26  ────────  BCLK / SCK
GPIO25  ────────  LRCK / WS
GPIO22  ────────  DIN  / SD
GND     ────────  GND
                （DAC 的 VCC 按模块要求接 3.3V 或 5V）

ESP32             WS2812 点阵
GPIO13  ────────  DIN
5V      ────────  VCC（灯多的话单独供电，共地）
```

---

## 3. 编译和烧录

```bash
# 装 PlatformIO（VSCode 插件或者命令行都行）
pip install platformio

# 编译
pio run

# 烧录（USB 线插板子）
pio run -t upload

# 看串口日志
pio device monitor
```

烧完以后：

1. 手机蓝牙搜 `AudioDock`，配对连接，放歌，DAC 输出声音；
2. 手机 WiFi 搜 `AudioDock-XXXX`，密码 `audiodock`，连上后浏览器打开 `http://audiodock.local`；
3. 串口敲 `help` 能看到所有命令。

---

## 4. 代码结构

```
src/
├── main.cpp            启动流程、串口命令、1 秒状态心跳
├── Config.h            引脚、缓冲区、频段、UUID 全在这里
├── AppState.h          全局状态 + 互斥锁
├── AudioPipeline.*     核心：环形缓冲 → EQ → 频谱 → 音量渐变 → I2S
├── Equalizer.*         RBJ 双二阶滤波器，三段 EQ
├── Spectrum.*          自研 512 点 FFT + 16 频段聚合
├── BtAudio.*           A2DP 接收，元数据/播放状态/连接状态回调
├── BleControl.*        BLE GATT 服务（状态 / 命令 / 频谱）
├── WebConsole.*        HTTP 服务 + JSON 接口
├── WebPage.h           网页（单文件，PROGMEM）
└── LedVisualizer.*     WS2812 点阵绘制任务
```

数据流：

```
手机 A2DP ──SBC解码──> 蓝牙协议栈任务
                          │ audioDataCallback() 只做一次拷贝
                          ▼
                    RingBuffer 32KB
                          ▼
                  音频任务（core 1, 优先级 19）
                    ├─ 三段 EQ
                    ├─ FFT 频谱 → 全局频谱数组 → 灯阵 / 网页 / BLE
                    ├─ 音量渐变（线性插值，防爆音）
                    └─ i2s_write() → DMA → DAC
```

更细的架构说明和面试问答见 `docs/` 目录：

- `docs/architecture.html` —— 架构图，浏览器直接打开
- `docs/架构说明.md` —— 分层、缓冲计算、任务优先级
- `docs/接线图.md` —— PCM5102 / MAX98357A / 灯板接线
- `docs/通信协议.md` —— 串口、BLE、HTTP 三套接口
- `docs/面试要点.md` —— 13 个可能被问的问题和答法

---

## 5. 我改了什么（和原库对比）

这是面试最容易被问的部分，先说清楚哪些是别人的、哪些是我的。

**原库提供的**：A2DP 连接管理、SBC 解码、AVRCP 元数据/控制、蓝牙事件处理。

**我自己写的**：

1. **独立音频输出通道**
   原库的默认输出是它自带的 I2S 类，切采样率时会直接去配置 I2S。我要在中间插 EQ 和频谱，所以用 `set_stream_reader(cb, false)` 把库的输出关掉，写了一个 `NullOutput` 空输出顶上去，I2S 完全由 `AudioPipeline` 用 ESP-IDF 驱动配置（8 个 DMA 缓冲 × 512 帧，约 93ms 余量）。

2. **三级缓冲的任务拆分**
   蓝牙回调里只做 `xRingbufferSend`，超时设 0，宁可丢帧也不阻塞协议栈任务；EQ、FFT、I2S 写入都放在独立的音频任务里，钉在 core 1 上，优先级 19。这样 WiFi 扫描、网页请求不会把音频卡出爆音。

3. **三段均衡器**
   按 RBJ Audio EQ Cookbook 推的双二阶系数：低频搁架 120Hz、中频峰值 1kHz（Q=0.9）、高频搁架 6kHz。DF2T 结构，左右声道独立状态，参数全 0 时自动旁路不浪费 CPU。

4. **自研 FFT 频谱**
   512 点 radix-2，Hann 窗，位反转表 + 旋转因子表预计算。频谱按对数分成 16 段（60Hz~16kHz），转 dB 后归一化，做了「快起慢落」平滑，鼓点打上去立刻亮、落下来慢慢收。

5. **音量渐变**
   直接乘增益会有"啪"的爆音，改成每个采样点走一小步，一块 512 帧内线性过渡到目标值。手机音量键的 AVRCP 绝对音量也会映射到这套音量上。

6. **双模控制通道**
   经典蓝牙跑 A2DP 的同时开 BLE（`ESP_BT_MODE_BTDM`），自定义 GATT 服务：状态特征（JSON 通知）、命令特征（写字符串）、频谱特征（16 字节二进制通知）。WiFi 侧是 AP 热点 + HTTP JSON 接口，网页单文件塞 PROGMEM，不占文件系统。

7. **灯效任务独立**
   WS2812 刷 256 颗灯要关中断 7ms 左右，放音频任务里会顶到 I2S。单独开个低优先级任务跑 25fps，音频不受影响。

---

## 6. 已知问题 / 下一步

- [ ] 实机还没接 DAC 和灯板，音频指标（THD、底噪）没测
- [ ] WiFi 和经典蓝牙共用 2.4G 射频，极端情况下（网页狂刷 + 放歌）可能有轻微卡顿，可以试固定 WiFi 信道、降低网页轮询频率
- [ ] 想加旋转编码器调音量、OLED 显示曲名
- [ ] AAC 解码（需要 ESP-IDF 5.5+ 的 managed decoder，现在跑的是 SBC）

---

## 7. 许可证

Apache License 2.0，见 `LICENSE`。原库版权归 Phil Schatzmann 和 Espressif，二次开发部分见 `NOTICE`。
