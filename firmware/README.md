# 固件入口约定

当前仅有设计说明，无可执行程序。实验端从 [M0](../docs/development.md) 开始建工程，后续按需添加模块，不提前堆放空实现。

| 模块 | 职责 |
|---|---|
| main | 组装各模块，启动失败时禁止输出动作 |
| board | 管理板卡版本、引脚、内存和音频通道 |
| audio | I2S 采集、声道和格式转换、音量统计 |
| speech | AFE 前端、WakeNet 唤醒、中文 MultiNet 检测 |
| command | 将模型编号映射到根 README 中的动作，去重，忽略未知结果 |
| safety | 第二阶段起统一处理超时、停止优先、互斥与复位 |
| actuator | 后续分开实现遥控器按键和小狗动作适配 |

## 建议串口协议

下面是**预期输出示例**。调试信息可附时间戳。动作码行保持稳定，便于实验端统计。

```text
AI_CAR_READY
AUDIO rms=123 peak=600
WAKE
CMD 1 FORWARD
CMD 5 STOP
```

测试映射时，编号 0、越界、空结果和唤醒超时均不得生成方向动作。前进 qian jin，后退 hou tui，左转 zuo zhuan，右转 you zhuan，停止 ting zhi。以实际模型要求生成词表，先采用官方现有唤醒词，不承诺自定义唤醒已可用。模型接入参考 [乐鑫中文命令词文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/speech_command_recognition/README.html) 和 [INMP441 数据手册](https://invensense.tdk.com/wp-content/uploads/2015/02/INMP441.pdf)。
