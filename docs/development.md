# 两台电脑的开发与同步

## 代码与文档端

项目目录为 D:\my-file\myCode\ai-car。使用 Qoder IDE、Git、Codex。已核对 Qoder 的 ms-vscode.cpptools 1.35.6 安装记录。未要求安装其他插件。这里不依赖完整 SDK，编辑器中的 ESP-IDF 头文件提示不能代替实验端构建。

## 实验端首次启动

1. 拉取 main，检查 git status -sb。确认这台电脑的系统、现有 ESP-IDF 环境和可用磁盘。完整开发环境是这台电脑的职责，是否已配置需现场检查。
2. 优先复用已有环境，缺失时使用 [乐鑫安装管理器](https://dl.espressif.com/dl/eim/)。进入已激活的 ESP-IDF 终端，运行下列命令，记录输出版本。目标芯片为 esp32s3。

   ```sh
   git --version
   idf.py --version
   cmake --version
   ninja --version
   xtensa-esp-elf-gcc --version
   ```
3. 对照 [ESP-SR 组件库](https://components.espressif.com/components/espressif/esp-sr) 核实依赖范围。此前讨论的 ESP-SR 2.6.2、中文 MultiNet6 和官方唤醒模型是候选，尚未锁定。先用最小程序验证环境，再加入语音组件。在实验端确认模型分区、Flash 容量和 PSRAM 实际可用，记录成功组合，勿直接套用其他音频板的接线。
4. 若 firmware 只有说明文件，先在该目录创建最小 ESP-IDF 工程，保留 README。根 CMakeLists.txt、main/CMakeLists.txt、main/main.c 齐全后再运行下面命令。最小程序启动输出 AI_CAR_READY 和板级内存信息，无动作输出。

   ```sh
   cd firmware
   idf.py set-target esp32s3
   idf.py build
   ```

   set-target 仅首次设置或切换目标时执行，切换前保留所需配置。正常增量开发只运行 build。
5. 用已验证可传数据的线只接开发板。对比插拔前后新增的设备，确认串口和 USB 桥型号；商家 FT232 标注待核实。不得猜 COM1 或 COM2。烧录会覆盖已有固件，先确认目标并处理需保留的出厂程序。以下 COM7 仅为例子。

   ```sh
   idf.py -p COM7 flash monitor
   ```

6. 复位确认日志，按 Ctrl+] 退出监视器。完成 M0 再按 [接线表](wiring.md) 和 [验收记录](test-records.md) 推进。上电后首次只测音频，禁止同时联动小车。

## Git 交接

两端共用 main 时一次只在一端修改。开工前拉取，完成后按实际改动选择文件。以下为仅更新测试文档的示例。

```sh
git status -sb
git pull --ff-only
# 执行本轮任务，记录结果后再提交
git add docs/progress.md docs/test-records.md
git diff --cached
git commit -m "记录实验端验证结果"
git push origin main
```

若工作区不干净或出现分叉，先保留本地修改并协商合并，不强推。Git 只同步已提交并推送的文件，不会同步工具链、编辑器或本地聊天记录。
