# 两台电脑的开发与同步

代码端用 Qoder 编辑源码和文档，执行 [电脑端回归](../firmware/README.md) 和固件构建。两端都能编译。仅实验端连接设备、检查串口、烧录和做实物测试。

## 0 · 两端编译准备

先读 [进度](progress.md)。保留已有工程，不重新创建。两端使用 ESP-IDF 5.5.2，缺失时使用 [乐鑫安装管理器](https://dl.espressif.com/dl/eim/)。M2 使用仓库中的 [依赖锁文件](../firmware/speech/dependencies.lock)，包含 ESP-SR 2.6.2 和 ESP-DL 3.3.13。首次下载依赖需要联网，板端运行无需网络。

在已激活的 ESP-IDF 终端，从仓库根目录开始：

```sh
git status -sb
git pull --ff-only
git rev-parse --short HEAD
idf.py --version
cmake --version
ninja --version
xtensa-esp-elf-gcc --version
```

工作区有改动时先协调，不直接拉取。以下 COM7 都是占位示例，替换为实测端口。仅首次进入每个工程时设置目标，重复 set-target 会重置现有配置。没有硬件时可分别构建两个工程，不执行 flash。

### 代码端只编译

在 PowerShell 中先点加载本机安装目录下的 `activate.ps1`（命令为点、空格、脚本路径）。在仓库根目录依次执行以下命令。M1 单独输出到已忽略的 local 目录，避免改变 M0 的默认配置。

```powershell
Set-Location firmware
idf.py -D IDF_TARGET=esp32s3 build
New-Item -ItemType Directory -Force local | Out-Null
Set-Content local/m1.defaults 'CONFIG_CAR_AUDIO=y' -Encoding ascii
idf.py -B local/m1 -D IDF_TARGET=esp32s3 -D "SDKCONFIG=$PWD/local/m1.sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;$PWD/local/m1.defaults" build
Set-Location speech
idf.py -D IDF_TARGET=esp32s3 build
```

确认 M0 的 sdkconfig 未启用 CAR_AUDIO，M1 的独立配置启用该项。M2 的 build/flash_args 应包含模型分区。引脚为 -1 时只能做编译检查。下文的接线、串口与烧录步骤仅供实验端执行。

## 1 · M0，只连接开发板

确认模组确为 16 MB Flash 版本。首次验板先不接麦克风。对比插拔前后新增串口，辨认 USB 转串口口；不要猜测驱动或 COM 号。烧录会改写原有固件和分区，先确认目标并处理需保留的出厂内容。

```sh
cd firmware
idf.py set-target esp32s3
idf.py build
idf.py -p COM7 flash monitor
```

复位三次检查 BOARD 和 AI_CAR_READY。默认 psram=disabled 仅说明尚未启用。确认 N16R8 后在 menuconfig 搜索 SPIRAM，启用外部内存和 Octal 模式，再次构建烧录，核对 16777216 字节 Flash 与 8388608 字节 PSRAM。异常先停在 M0。按 Ctrl+] 退出串口监视器。

## 2 · M1，验证单麦采音

按 [接线表](wiring.md) 断电接好，仍在 firmware 目录。运行 idf.py menuconfig，在 AI Car 中启用 CAR_AUDIO，在 AI Car microphone pins 中填写 CAR_BCLK、CAR_WS、CAR_SD。默认值均为 -1，必须依据实物核对。SD 是麦克风输出、开发板输入。

```sh
idf.py build
idf.py -p COM7 flash monitor
```

检查 AUDIO 每秒变化。若仅有启动日志，确认 CAR_AUDIO 已开启。若持续全零或削顶，按 [问题清单](issues.md) 检查。通过 M1 后记下三个 GPIO，退出监视器。

## 3 · M2，离线中文识别

从 firmware 进入独立的 speech 工程。首次配置可能需下载较大的依赖和模型。该工程不继承 M1 的 sdkconfig。

```sh
cd speech
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py partition-table
```

按本板 M1 实测设置 BCLK=4、WS=5、SD=6。确认单麦左通道、Octal PSRAM、16 MB Flash、mn6_cn（停用 WakeNet，旧配置需取消 wn9_hilexin）。检查 build/srmodels/srmodels.bin 已生成，模型大小不超过 0xAF0000，确认烧录参数包含该文件。当前为单应用实验分区（5 MiB 应用，余下给模型），不支持 OTA。缺模型或分区不符时暂停，不执行擦除操作。

```sh
idf.py -p COM7 flash monitor
```

用完整 flash 写入分区表、应用和模型。看到 SPEECH_READY 后说“小车小车”，看到 WAKE 后说“前进”，预期 CMD 1 FORWARD。随后直接说下一条，逐条等待 CMD，不接车。成功后保存环境版本，提交经验证的必要默认配置，不提交生成的 sdkconfig 和模型。

### 在电脑上看串口输出

烧录后直接看运行 `flash monitor` 的终端。已烧录 M2 时，在实验端 ESP-IDF 终端的 `firmware/speech` 目录运行 `idf.py -p COM7 monitor` 即可，替换为实际端口。若错过启动日志，按一次板上 RESET。以下是预期示例，省略其他日志。

| 操作 | 终端新出现的行 |
|---|---|
| 等待模型就绪 | `SPEECH_READY` |
| 说“小车小车” | `WAKE` |
| 看到 WAKE 立即说“前进” | `CMD 1 FORWARD` |

先直接说“前进”，确认没有 CMD。再说“小车小车”，看到 WAKE 后保持安静，确认约 10 秒后出现 TIMEOUT。最后按上表验证一次完整流程。一次唤醒可以连续发令。每条有效口令（含停止）之后重新计时 10 秒。每次发令只应出现一条与[口令表](../README.md)编号和英文都一致的 CMD。TIMEOUT 后重新唤醒。REJECT 不续时，可在剩余时间内重说。语音会话与运动截止时间相互独立。持续看到 AUDIO 时先核对是否仍在运行 M1。按 Ctrl+] 退出监视器。

## 4 · 引导式验收

关闭串口监视器后切回仓库根目录，在含 pyserial 的 IDF Python 环境运行。先做每词一次的快速检查，再做完整测试。使用未占用的新文件名。

```sh
cd ../..
python tools/acceptance.py COM7 local/quick.csv --rounds 1 --noise-seconds 0
python tools/acceptance.py COM7 local/baseline.csv
```

连续使用场景可运行 `python tools/acceptance.py COM7 local/series.csv --series`，替换端口和输出文件名。回车自动复位。成人距麦克风约半米，按提示完成十轮，每轮唤醒一次、随机五词，逐条等待提示，最后静音和非指令观察 300 秒，再说一次“小车小车”确认在线。发生超时按提示重唤醒。该统计与逐条唤醒基线分开记录，延迟另测。

单次唤醒验收可运行 `python tools/acceptance.py COM7 local/continuous.csv --continuous`（替换端口号），依次说前进、左转、右转、后退、停止，随后等到 TIMEOUT。默认模式仍按独立样本反复唤醒，便于统计唤醒率。工具会提示复位、逐次说话，默认每词 10 次、最后 300 秒观察非指令触发。仅保存分类结果，CSV 位于忽略目录。correct 正确，wrong 错误，no_wake 未唤醒，miss 唤醒后无有效命令，duplicate 重复，unexpected 时序异常。出现重启、断线、异常时核查并重测。无输出不能证明设备在线。说完到结果的延迟需另行计时。

例如屏幕显示 `WAKE → 前进` 是提示你现在说“前进”。随后看到 `correct ['WAKE', 1]` 才表示本轮匹配。工具将完整 CMD 行转换为编号后显示。

## 5 · Git 交接

在 [测试记录](test-records.md) 填写被测提交、实测环境、数据及限制，更新进度及问题清单。按 [协作规则](../AGENTS.md) 逐项暂存、检查、提交、推送并核对远端。不要上传原始音频、本机路径、账号或未脱敏日志。

若连续验收末尾在线确认未通过，保持车辆断开，用新文件单独补测，例如 `python tools/acceptance.py COM7 local/noise-retest.csv --noise-only`。按实际串口替换 COM7。回车后自动复位并观察 300 秒。观察期间不说唤醒词。结束后按回车，见提示后 20 秒内说“小车小车”。核对非指令事件和在线确认 verified，后者仅表示收到了唤醒响应。

### M2 折纸声诊断

串口速率 115200。保持车辆断开，成人距单麦约半米。每轮说一次“小车小车”，收到 WAKE 后约 2 秒按提示操作一次，随后保持安静到 TIMEOUT。八轮顺序为安静、前进、折纸、停止、折纸、前进、安静、停止。未唤醒单列，未提示前发生的动作单列。实验端脚本仅保留本地事件和数值，不保存音频。

- DIAG 在识别结果处理后输出。n 为实际候选数，后续各项为编号和 MultiNet 原始分数，最多五项，6 为唤醒。分数没有经过准确率校准。gate=1 仅表示本次语音活动检查放行，实际动作看 CMD。
- seg 为最近一次语音活动段编号，ms 是该段截至当前累计的 VAD 语音帧时长。active=1 时尚未结束，按相同 seg 的 VAD_END 查看最终时长。静音中重复显示旧段不代表有新语音。提示到结果的时间不能代替口令结束到结果的延迟。

b2792fb 起，BLOCK EARLY_MOTION 表示语音活动期间出现移动候选，或该段已限制为仅允许停止。复测时分别统计 CMD、提前拦截、未检测到新语音及超时。停止被误识别为移动、停止无输出都需单独记录。

### 单次唤醒验收与分段日志

新固件在车辆断开时运行。先单独完成非指令观察。用实测串口替换示例值，使用新文件名。

```powershell
python tools/acceptance.py COM7 local/wake-once.csv --wake-once --rounds 10
```

每轮提示后只说一遍“小车小车”，不补说。5 秒内未收到唤醒记为 no_wake，再留 2 秒检查迟到响应。收到 WAKE 后应保持安静直到 TIMEOUT。额外事件或未按时待机记为 unexpected 并中止。工具不分析发音次数，现场重复说的轮次需另标无效。无响应时复核串口在线情况。

MN_START 记录新解码窗口与前缀字节数。MN_TIMEOUT 是模型超时，TIMEOUT 是会话待机。NO_MATCH 表示窗口结束或新语音开始时上段仍有未使用的许可，需结合 BLOCK 看原因。BLOCK ASLEEP 是待机时忽略的非唤醒候选。诊断信息不含音频。
