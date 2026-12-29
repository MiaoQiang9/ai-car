# 第一阶段 · 两个独立 ESP-IDF 工程

从 [实验端操作指南](../docs/development.md) 开始。两个工程共用 common 目录，各有独立的 sdkconfig、build 和入口。两次烧录会替换当前应用，实验顺序为 M0 → M1 → M2。所有模式仅输出串口文本，无车辆控制、联网或音频文件写入。

| 目录 | 功能 | 预期日志 |
|---|---|---|
| firmware/main | M0 默认只检查板卡；启用 CAR_AUDIO 后进入 M1 | BOARD、AI_CAR_READY、AUDIO |
| firmware/common/audio.c | I2S 标准双 32 位时隙，取左声道转 16 kHz 单声道 PCM | 短读和超时终止采集 |
| firmware/common/core.c | 命令表、识别窗口、引脚筛查、音量统计 | 与 [电脑端单测](../tests/core_test.c) 共享 |
| firmware/speech/main | M2 单麦前端、MultiNet6，持续识别一个唤醒短语和五条口令 | SPEECH_READY、WAKE、CMD 或 TIMEOUT / REJECT |

## 如何看日志

以下是预期格式，不是实机记录。M1 每秒输出均方根幅度、峰值、达到数字上下限的样本数。M2 待机时忽略动作词，只响应“小车小车”，看到 WAKE 后逐条说口令，每次有效口令后重新计时 10 秒。只接受模型首选编号，空结果或未知编号拒绝。停止后仍可继续说话，TIMEOUT 后才需要再次唤醒。MultiNet 每轮的 6 秒内部超时不会关闭会话。

```text
AI_CAR_READY
AUDIO rms=123 peak=600 clipped=0

SPEECH_READY
WAKE
CMD 1 FORWARD
CMD 5 STOP
TIMEOUT
```

出现 HALT 时检查前面的错误信息，修正配置后复位。编号以 [命令表](../README.md) 为准。当前 STOP 也在唤醒窗口内识别，不能用于运动急停。第二阶段必须单独设计停止保护。

## 电脑端回归

在仓库根目录用 Python 3 运行。单测不需要串口、pyserial 或 ESP-IDF。

```sh
python -B -m unittest discover -s tests -v
```

若有本机 C11 编译器，可把下例的 cc 换成 clang、gcc 或 zig cc，输出放到临时目录。PowerShell 示例：

```powershell
cc -std=c11 -Wall -Wextra -Werror -Ifirmware/common firmware/common/core.c tests/core_test.c -o "$env:TEMP/ai-car-core.exe"
if ($LASTEXITCODE -eq 0) { & "$env:TEMP/ai-car-core.exe" }
```

参考 [ESP-SR 2.6.2 对应源码](https://github.com/espressif/esp-sr/tree/bb552f1a559396a17681299cb3e199a0f1a4520a)、[乐鑫中文命令词说明](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/speech_command_recognition/README.html)、[INMP441 数据手册](https://invensense.tdk.com/wp-content/uploads/2015/02/INMP441.pdf)。
