# TJC 串口屏工程和下载

目标为 TJC3224T128-011R-A01，编辑器型号选择 **TJC3224T128_011**，90 度横屏，320×240。

- [串口命令示例](../../firmware/hmi/page0-串口命令.txt) 可用于调试。[固件绘制逻辑](../../firmware/AquaRack/hmi_display.cpp) 每秒发送液位、泵、故障和联网状态。
- 固件发送 ASCII 命令，9600 8N1，每条末尾为 `FF FF FF`。屏幕上 `E0` 表示当前没有锁定故障，UP/DN 或 UPPER/LOWER 表示上、下层。绑定 DS18B20 ROM 前，水温显示 T0/T1。当前 `pH 6.80 SIMULATED` 明示该值为模拟；关掉模拟后缺测时显示 `pH --`。
- [AquaRack.HMI](../../firmware/hmi/AquaRack.HMI) 是同型号编辑工程底稿。打开后检查 page0、文本控件 `t0` 和字库 0。若字库列表为空，导入同目录 `Aqua16.zi`。按“编译”，看到成功后通过“文件 → TFT 输出”保存该型号的 TFT。
- 绿色界面仍在选稿阶段。当前工程和固件里的绘图函数可以用于核对串口，实体屏显示效果及 TFT 下载仍需验证。

用原厂 USART HMI 下载时，先断开屏幕与 P4 的信号线，再将电平匹配的 USB-TTL 下载器 TX 接屏 RX、RX 接屏 TX、GND 接屏 GND。屏单独使用铭牌要求的稳压电源。工具里确认目标型号、选实际 COM 口，点下载。屏幕复位后关电，恢复屏 RX 到 GPIO6、GND 共地。屏 TX 在本版正常运行中留空。

屏幕编译与下载流程见 [淘晶驰说明](https://www.tjc1688.com/contents/25/463.html)。
