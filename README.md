# AI Car · 从语音遥控车到儿童陪伴小狗

我们想为约 5 岁的孩子做一只会听指令、会对话、能感知周围环境的智能小狗。家里已有一辆四轮遥控车和独立的四键遥控器，先用它验证关键问题：孩子说话后，设备能否听懂，并在该停的时候停下来。

**当前准备进入第二阶段，断电拆检原装四键遥控器。** ESP32-S3 和 INMP441 已实现五条离线语音口令，当前只输出串口动作码。保留原车和遥控器的无线电路，暂不接线、不驱动电机。

已提交 [板卡与单麦自检](firmware/main/main.c)、[离线语音识别](firmware/speech/main/speech.c) 和 [引导式验收工具](tools/acceptance.py)。电脑端逻辑测试和两个 ESP-IDF 工程的 M0、M1、M2 构建均已通过。M0 与 M1 基础采音实机通过，M2 支持一次唤醒连续发令。先说“小车小车”，看到 WAKE 后逐条说口令，每次有效口令后重新计时 10 秒。本轮原型测试已收尾，详见[当前进度](docs/progress.md)和[测试记录](docs/test-records.md)。

## 换电脑后从这里开始

已有仓库先运行 `git status -sb`，工作区干净时运行 `git pull --ff-only`。首次使用可执行以下命令。

```sh
git clone https://github.com/MiaoQiang9/ai-car.git
cd ai-car
git status -sb
```

1. 阅读 [协作规则](AGENTS.md) 和 [当前进度](docs/progress.md)，确认这台电脑的角色和第一项任务。
2. **代码端**使用 Qoder 编辑，运行 [电脑端回归](firmware/README.md)，编译固件并依据实验端结果修正实现。烧录与硬件调试仅在实验端进行。
3. **实验端**按 [环境与烧录流程](docs/development.md) 完成工具链检查和最小串口验证。拿到实物后先核对板子，再接麦克风。
4. 将结果写进 [测试记录](docs/test-records.md)，更新进度并推送。下一台电脑按提交号继续。

给另一台电脑上的 AI 直接发送这段话即可开始：

> 这是实验端。先读 README.md、AGENTS.md 和 docs/progress.md。保留已烧录的语音固件，从断电拆检原装遥控器开始。先核对电路板正反面照片，整理四键触点和供电测量计划。暂不接 ESP32，不做车辆运动测试。

## 验收时应该看到什么

| 说出的口令 | 串口动作码 | 固定编号 |
|---|---|---:|
| 前进 | FORWARD | 1 |
| 后退 | BACKWARD | 2 |
| 左转 | LEFT | 3 |
| 右转 | RIGHT | 4 |
| 停止 | STOP | 5 |

每个动作使用唯一编号。额外说法待基线实测后再加入。

## 文档索引

| 想了解的内容 | 入口 |
|---|---|
| 为什么先做车、后续做到什么程度 | [项目规划](docs/project-plan.md) |
| 已有哪些工具、还要买什么 | [硬件与采购](docs/hardware.md) |
| 哪些线能接、哪些要等确认 | [接线与检查](docs/wiring.md) |
| 固件边界和接口 | [固件目录](firmware/README.md) |
| 当前风险与排错顺序 | [问题清单](docs/issues.md) |
| 测试结果和验收条件 | [测试记录](docs/test-records.md) |
