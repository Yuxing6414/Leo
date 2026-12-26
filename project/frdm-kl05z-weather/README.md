# FRDM-KL05Z 家庭气象节点

使用 FRDM-KL05Z（MKL05Z32VFM4，Cortex-M0+）采集温度、相对湿度、气压和照度。固件为裸机 C，默认每 2 秒通过 OpenSDA 虚拟串口输出一条 JSON，不依赖 RTOS 或 MCUXpresso SDK，不包含联网、存储或显示功能。

| 必装传感器 | 输出用途 | I²C 7 位地址 |
| --- | --- | --- |
| BMP280 | 气压；内部温度仅用于气压补偿 | `0x76` / `0x77` |
| AHT20 | 温度、相对湿度 | `0x38` |
| BH1750 | 照度 | `0x23` / `0x5C` |

固件自动探测地址，不需要修改编译选项。三颗传感器均正常读取时才输出完整的成功帧。

## 代码架构图

```mermaid
flowchart TB
    subgraph MCU["FRDM-KL05Z 固件"]
        Layout["kl05z.ld：Flash / SRAM 布局"]
        Reset["startup.S：复位入口，初始化 .data / .bss"]
        App["main.c：采样调度、故障重试、JSON 输出"]
        Driver["bmp280.c：探测、气压测量与温度补偿"]
        AhtDriver["aht20.c：AHT20 初始化、测量、CRC 校验"]
        LightDriver["bh1750.c：BH1750 探测与照度换算"]

        subgraph BSP["板级驱动 board.c / board.h"]
            Timer["SysTick：毫秒计时和延时"]
            I2C["I2C0：寄存器读写与直接收发"]
            UART["UART0：串口发送"]
        end

        Layout -.-> Reset
        Reset -->|进入 main| App
        App -->|气压| Driver
        App -->|温湿度| AhtDriver
        App -->|照度| LightDriver
        App -->|安排采样周期| Timer
        Driver --> Timer
        AhtDriver --> Timer
        LightDriver --> Timer
        Driver --> I2C
        AhtDriver --> I2C
        LightDriver --> I2C
        App -->|发送正常或错误 JSON 帧| UART
    end

    Pressure["BMP280 · 0x76 / 0x77：气压"]
    Aht["AHT20 · 0x38：温度、湿度"]
    Light["BH1750 · 0x23 / 0x5C：照度"]
    Bridge["OpenSDA：USB 虚拟串口"]
    Host["accept_weather.py：检查读数、帧格式和到达间隔"]

    I2C <-->|SCL PTB3 / SDA PTB4| Pressure
    I2C <-->|共用 I2C0 总线| Aht
    I2C <-->|共用 I2C0 总线| Light
    UART -->|TX PTB1 · 115200 8N1| Bridge
    Bridge -->|逐行 JSON| Host
```

默认每 2 秒采样一次。任一模块初始化或读取失败时，本轮仅输出错误帧；下一轮重试故障模块，不沿用旧读数。`make test` 使用模拟 I²C；`accept_weather.py` 则通过 OpenSDA 检查实板输出。

## 硬件接线

| BMP280 / AHT20 / BH1750 模块 | FRDM-KL05Z | 说明 |
| --- | --- | --- |
| VCC / VIN | 3.3 V | 确认模块支持 3.3 V 供电，I²C 信号不得上拉到 5 V。 |
| GND | GND | 共地。 |
| SCL | D15 / PTB3（J7-10） | I2C0 时钟。 |
| SDA | D14 / PTB4（J7-9） | I2C0 数据。 |

- D14/D15 是独立的 I²C 引脚，不是 A4/A5。开发板已有上拉电阻，通常无需另加。
- 三块模块的 SDA、SCL、3.3 V、GND 分别并联，不需要额外的 I²C 引脚。若多个模块自带上拉，确认并联后的总上拉电阻合适，不要额外加上拉。
- BMP280 若引出 `CSB`/`CS`，将其拉高至 3.3 V 以选择 I²C；`SDO` 接 GND 选择 `0x76`，或接 3.3 V 选择 `0x77`。
- AHT20 的 7 位地址固定为 `0x38`。BH1750 的 `ADDR` 接 GND 为 `0x23`，接 3.3 V 为 `0x5C`。
- 将温湿度模块放在通风处，避开开发板、阳光直射和其他热源，以减少测温偏差。BH1750 的感光面朝向要监测的区域，避免被外壳遮挡；窗边长期直晒可能导致照度饱和。

## 编译与测试

安装 GNU Make 和 [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain)，确保 `arm-none-eabi-gcc`、`arm-none-eabi-objcopy` 和 `arm-none-eabi-size` 位于 `PATH`。在本目录运行：

```sh
make
make size
make test
```

`make test` 只需宿主机的 C 编译器，也可指定 `make test HOST_CC=clang`。测试通过模拟 I²C 验证 BMP280 的探测和温度补偿、AHT20 的初始化与 CRC，以及 BH1750 的双地址探测、照度换算和异常处理。Arm 交叉编译、镜像布局及宿主机单元测试已通过；尚未上板验证。

| 产物 | 用途 |
| --- | --- |
| `build/weather.elf` | 带调试符号，可用于 SWD 调试。 |
| `build/weather.srec` | Motorola S-record，供支持该格式的 OpenSDA 烧录固件使用。 |
| `build/weather.bin` | 原始二进制镜像；若烧录工具要求填写加载地址，使用 `0x00000000`。 |

如需将采样周期改为 5 秒，运行 `make SAMPLE_PERIOD_MS=5000`；恢复默认值，运行 `make`。工具链不在 `PATH` 时可指定 `CROSS_COMPILE=/path/to/toolchain/bin/arm-none-eabi-`，末尾的连字符需保留。

## 用 IDE 编译与下载

复制或解压时保留整个工程目录；IAR 和 Keil 从相对路径引用同一份 `main.c`、`board.c` 和三个传感器驱动。目标是 **MKL05Z32VFM4**（Cortex-M0+、32 KiB Flash、4 KiB RAM）。各工程均使用自己的启动文件与链接配置，保留 `0x00000400–0x0000040F` 的 Flash 配置字段；不要另外加入 IDE 自动生成的启动文件。

| IDE | 工程入口 | 构建与下载 |
| --- | --- | --- |
| **IAR Embedded Workbench for Arm** | [`ide/iar/weather.eww`](ide/iar/weather.eww)（工作区）、[`weather.ewp`](ide/iar/weather.ewp) | 打开工作区，选 `Debug`，执行 **Project → Make**。若器件未识别，在 **General Options → Target** 选择 `MKL05Z32xxx4`，并保留自定义 ICF。C-SPY 默认选 **CMSIS DAP / SWD**；如 OpenSDA 使用其他固件，请换匹配的驱动。确认 KL05 Flash loader 后执行 **Download and Debug**。 |
| **Keil µVision 5** | [`ide/keil/weather.uvprojx`](ide/keil/weather.uvprojx) | 在 Pack Installer 安装 `Keil.Kinetis_KLxx_DFP` 1.15.1（含 `MKL05Z32xxx4`），使用 **Arm Compiler 6** 构建。首次下载前在 **Options for Target → Debug / Utilities** 选择对应 SWD 探针，并在 Flash Download 中选 `MK_P32_48MHZ.FLM`（`0x00000000` 起的 32 KiB P-Flash），再执行 **Flash → Download**。 |
| **MCUXpresso IDE** | 根目录 [`.project`](.project) 和 [`.cproject`](.cproject) | 用 **File → Import → General → Existing Projects into Workspace** 选择工程根目录；作为外部 Makefile 工程导入，不让 IDE 生成 Makefile。确认 IDE 环境能找到 GNU Make 和 `arm-none-eabi-*`，执行 **Build Project**，ELF 为 `build/weather.elf`。 |

MCUXpresso 沿用同一套 GNU Makefile，不依赖 SDK 工程模板；Windows 上需确保 IDE 的构建环境也有 `mkdir`、`rm`、`touch` 等 POSIX 命令（例如使用 MSYS2）。调试时选择 `build/weather.elf`、SWD 探针和 **MKL05Z32** 目标；老款 KL05 是否出现在 LinkServer 的器件列表中取决于安装版本；支持该命令的版本可运行 `LinkServer devices --all --id --filter kl05` 查看。如果当前 IDE 或探针固件不支持该器件，也可使用支持该探针的烧录工具，或按下节用 OpenSDA 烧录磁盘下载 `weather.srec` / `weather.bin`。**OpenSDA 是调试接口硬件，CMSIS-DAP、P&E 和 J-Link 等固件需要使用各自对应的调试驱动**；能打开虚拟串口不代表调试驱动已可用。

IAR 的调试镜像为 `ide/iar/Debug/Exe/weather.out`；Keil 输出 `ide/keil/Objects/weather.axf` 与 `weather.hex`。需在 IAR 或 Keil 修改采样周期时，可在 C 编译器的预处理宏中添加 `SAMPLE_PERIOD_MS=5000`；串口验收时对应指定 `--period 5`。

## 烧录与查看数据

1. 用支持数据传输的 USB 线连接开发板的 **OpenSDA Mini-USB（J2）** 接口。
2. 如果 OpenSDA 提供烧录磁盘，复制其支持的 `weather.srec` 或 `weather.bin`；如果没有烧录磁盘，可使用兼容的 SWD 调试器通过 `weather.elf` 烧录。
3. 打开 OpenSDA 虚拟串口，设置为 **115200 baud、8N1、无流控**。例如在 macOS 上用 `ls /dev/cu.*` 找到新增的设备，再运行 `screen /dev/cu.usbmodemXXXX 115200`，以实际设备名替换示例。烧录后若无输出，按一次开发板的复位键。

每行是一条 JSON，行尾为 CRLF。成功帧示例：

```json
{"status":"ok","temperature_centi_c":2508,"humidity_milli_pct":53534,"pressure_pa":100653,"illuminance_lux":308}
```

| 字段 | 换算 | 示例 |
| --- | --- | --- |
| `temperature_centi_c` | 除以 100 得到 °C，有符号 | 25.08 °C |
| `humidity_milli_pct` | 除以 1000 得到 %RH | 53.534 %RH |
| `pressure_pa` | 单位是 Pa，除以 100 得到 hPa | 1006.53 hPa（传感器处的气压，未折算海平面） |
| `illuminance_lux` | 四舍五入到整数 lx | 308 lx |
| `illuminance_saturated`（仅饱和时出现） | `true` 表示达到满量程，不能把输出当作准确照度 | 默认模式约 54,613 lx 达到数字满量程 |

BH1750 使用连续高分辨率模式，首次转换等待 185 ms，之后随气象采样周期读取。若采样周期短于光照传感器的转换时间，相邻帧可能来自同一次照度转换。

任一模块采集失败时输出错误帧，不带旧读数或部分读数：

```json
{"status":"error","reason":"bmp280_not_found"}
```

- `bmp280_not_found` / `bmp280_i2c_error` / `bmp280_timeout` / `bmp280_invalid_data`：BMP280 未识别、通信失败、转换超时或校准/测量数据无效。检查模块型号、供电、SCL/SDA 和 CSB/SDO。
- `aht20_not_found` / `aht20_i2c_error` / `aht20_timeout` / `aht20_invalid_data`：AHT20 未应答、通信失败、转换超时或校准状态/CRC 无效。
- `bh1750_init_failed` / `bh1750_i2c_error`：BH1750 未应答或模式配置失败，或初始化后的读操作失败；检查 3.3 V、共地、ADDR 和总线接线。
- **没有串口设备**：确认使用 OpenSDA 接口和数据线，且 OpenSDA 固件支持虚拟串口。也可用 3.3 V USB-UART，将适配器 RX 接到开发板 D1（PTB1 / UART0 TX），并连接 GND。

## 上板串口验收

关闭 `screen` 等占用串口的终端。建议在 Python 虚拟环境中安装 `pyserial`，然后用实际的 OpenSDA 设备名运行：

```sh
python3 -m venv build/serial-venv
source build/serial-venv/bin/activate
python -m pip install pyserial
python -m serial.tools.list_ports
python accept_weather.py --port /dev/cu.usbmodemXXXX
```

[`accept_weather.py`](accept_weather.py) 默认检查连续 6 帧和 5 个相邻间隔，要求每帧都有四项读数。默认范围为 **0–50 °C、10–95 %RH、800–1100 hPa、0–54,613 lx（不能饱和）**，采样间隔要求 **2.0 ± 0.3 s**。脚本会打印实测读数和各间隔；缺项、超限、饱和、固件报错、无效 JSON 或等待超时都会使验收失败。打开串口时先清除已缓冲数据，并允许跳过开头一条不以 `{` 开头的残帧。

如果固件用 `make SAMPLE_PERIOD_MS=5000` 编译，验收时也要指定 `--period 5`。可用 `--tolerance` 指定绝对容差（秒），用 `--temperature MIN MAX`、`--humidity MIN MAX`、`--pressure MIN MAX`、`--illuminance MIN MAX` 调整现场范围。例如高海拔地区可用 `--pressure 650 1100`，室内可用 `--illuminance 0 2000` 缩小验收范围。退出码 `0` 为通过，`1` 为验收失败，`2` 为参数、依赖或串口错误。

验收检查的是读数合理性和主机端的串口到达间隔，不替代仪器校准；USB 缓冲、操作系统调度也可能影响间隔测量。

## 源码入口

| 文件 | 职责 |
| --- | --- |
| [`main.c`](main.c) | 采样周期、故障重试、JSON 输出。 |
| [`bmp280.c`](bmp280.c) | BMP280 探测、校准寄存器解析、单次测量和气压补偿。 |
| [`aht20.c`](aht20.c) | AHT20 初始化、单次测量、帧 CRC 校验和定点换算。 |
| [`bh1750.c`](bh1750.c) | BH1750 地址探测、连续测量配置、照度与满量程判断。 |
| [`board.c`](board.c) | 时钟、SysTick、UART0 和 I2C0。 |
| [`startup.S`](startup.S) / [`kl05z.ld`](kl05z.ld) | 复位入口、中断向量、Flash 配置和存储布局。 |
| [`test_bmp280.c`](test_bmp280.c) / [`test_aht20.c`](test_aht20.c) / [`test_bh1750.c`](test_bh1750.c) | 使用模拟 I²C 的宿主机传感器测试。 |
