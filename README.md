# OTA_learning

STM32 OTA 在线升级学习项目（尚硅谷 OTA 课程）

## 目录结构

| 目录/工程 | 说明 | Flash 区 |
|---|---|---|
| `01_bootloader演示案例` | Bootloader 演示工程（串口 IAP，状态机版） | 0x08000000 ~ 0x08004000（16KB） |
| `P02_bootloader_hal` | Bootloader（HAL 库） | 0x08000000 ~ 0x08004000 |
| `P03_bootloader_reset_hal` | Bootloader 增强版（APP 主动复位进升级） | 0x08000000 ~ 0x08004000 |
| `P00_getway_led1_hal` | 网关 LED 工程 | APP 区 |
| `P01_led1` / `P01_led2` | APP 演示程序（LED） | 0x08004000 起（496KB） |
| `02_完成CAN的双端通信` | CAN 双端通信 | - |
| `03_CAN完成程序升级` | CAN 通道 OTA 升级 | - |
| `bin/` | 预编译固件（A=0x08004000 偏移 / B=0x08000000 起始） | - |

## 串口升级协议（P02）

1. Bootloader 上电打印 `bootloader start`，等待命令
2. 上位机发送 `start:<len>`（len = bin 字节数）
3. 随后以二进制发送原始 bin 数据流（UART IDLE 空闲帧中断逐包接收，缓冲 512B）
4. 2s 无数据（或 KEY1）判定传输完成 → 长度校验 → 跳转 APP

> 注意：波特率已由 9600 调整为 **115200**（9600 长文件易丢字节，实测丢 549B）
> SSCOM 发送 bin 时：不勾"加回车换行"、不勾"HEX发送"（保持二进制原样）

## 参考

- 排查记录见个人知识库《STM32 Bootloader串口升级排查记录_20260813》
- 配套 APP 工程需设置 IROM1 = 0x08004000，并重定位向量表（SCB->VTOR）
