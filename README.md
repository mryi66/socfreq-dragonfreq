# Soc 智能龙频

Android ARM64 Root 调频模块，提供分应用档位、CPU 动态封顶、深睡设置和可选的游戏调频。基于梦笙 Mess1on 与 Ktwo 的 [Soc-Freqcap](https://github.com/Mess1on/Soc-Freqcap)，融合 2.3 日用方案与 2.5 Beta6 深睡功能，由 [mryi66](https://github.com/mryi66) 维护此版本。

**游戏调频引擎来自 [shadow3aaa/fas-rs](https://github.com/shadow3aaa/fas-rs) 的 [v4.9.2 官方发布](https://github.com/shadow3aaa/fas-rs/releases/tag/v4.9.2)**，作者为 shadow3（@shadow3aaa）及项目贡献者。龙频使用原版引擎采集帧时间、调整 CPU 频率，负责游戏白名单、启停与退出恢复，并在 WebUI 中提供设置和状态显示。

**[下载 ARM64 安装包](https://github.com/mryi66/socfreq-dragonfreq/releases/download/v2.5-beta6-dragonfreq-fas-rs-4.9.2/socfreq-dragonfreq-fas-rs-4.9.2-arm64.zip)** · [版本说明与校验值](https://github.com/mryi66/socfreq-dragonfreq/releases/tag/v2.5-beta6-dragonfreq-fas-rs-4.9.2) · [完整源码包](https://github.com/mryi66/socfreq-dragonfreq/releases/download/v2.5-beta6-dragonfreq-fas-rs-4.9.2/socfreq-dragonfreq-fas-rs-4.9.2-source.zip) · [历史版本](https://github.com/mryi66/socfreq-dragonfreq/releases)

## 安装与升级

本版为 **V2.5 Beta6 + FAS-rs 4.9.2**，版本码 `25015`，模块 ID 保持 `soc_freqcap`。交流群 1032437825。

1. 升级前导出原有参数。已使用集成版的用户可单独备份 `/data/adb/soc_freqcap/fas.conf`，龙频的常规导出不含此文件。
2. 在 KernelSU 管理器中从本地安装 `-arm64.zip`，直接覆盖旧版并重启。先卸载会清除模块数据。
3. 首次安装默认关闭 FAS-rs。关闭时，游戏沿用龙频原有的交还系统策略。已经设置过 FAS-rs 的用户升级时会保留配置。

## 开启 FAS-rs

FAS-rs 需要 **Android 12+、Linux 5.8+、64 位游戏**，内核还需支持 eBPF、uprobe 和私有挂载。请先停用独立 FAS-rs 和其他会同时控制 CPU 频率的调度模块并重启。

1. 进入 **WebUI → 应用 → FAS-rs**，打开开关，选择省电、平衡、性能或极速。默认档位为平衡。
2. 在同页的 **游戏白名单** 中添加游戏。一般可用自动匹配。若需指定目标，在「高级设置 → 游戏目标帧率」中从白名单选择游戏，填写如 `com.tencent.jkchess=60` 并保存。此项仅指定目标帧率。
3. 全屏进入游戏，等待画面稳定。启动时短暂显示「等待游戏帧」属正常现象。打开小窗可能让游戏失去焦点并暂停采样。
4. 退出游戏后保持开关开启，在卡片点「刷新状态」。待机时可查看本次开机的「最近一次」记录。「已进入调频」表示引擎开始执行策略，目标 FPS 与实际帧率可能有差别。

失焦、熄屏或停用时，龙频停止游戏引擎并恢复 CPU 限制。若环境不支持或引擎异常，游戏回退到系统调度。详见[兼容性、帧率设置与日志说明](module/fas/INTEGRATION.md)。

## 延续的修复

- 修复亮屏低载后，负载升高时 CPU 上限仍可能停在约 1 GHz 或中间档的问题。守护进程会按簇复核异步写入结果，避免把写入前的旧读数误判为厂商限频。
- 同一轮巡检不再重复统计旧读数。关闭动态封顶或使用智能模式时，如果系统未采用目标上限，守护进程会延后重试，减少无效写入。
- 应用分类上限按可用频点向下对齐，分应用专属档增加有限次数的回读检查。保留厂商更低的限制和上一版的闹钟深睡修复。

省电模式仍会在静置时将频率上限降至 960 MHz 附近。在部分设备上，首页会显示 1.00 GHz。这里显示的是允许的最高频率，实际运行频率可以更低。

**已知限制**　在模拟上限延迟数秒才生效的情况下，退出专属档或切换应用分类后仍可能停留在旧上限。不同设备的帧采集、温控和厂商调度行为也可能不同。

## 构建和验证

使用 Python 3.11+ 和 Zig 0.17.1 可离线构建模块，回归测试另需宿主机 GCC。可用 `--zig /path/to/zig` 指定编译器。产物为 `dist/socfreq-dragonfreq-fas-rs-4.9.2-arm64.zip`。

```sh
python tools/build.py
python tests/run_regression.py
python tests/run_caps_regression.py
python tests/test_fas_config.py
```

构建脚本编译龙频守护程序，并校验随仓库提供的官方 ARM64 引擎。要单独编译引擎，请参照 [FAS-rs 构建流程](https://github.com/shadow3aaa/fas-rs/blob/0a98c9579cc4f0404f58abca88f2c2ac33b122d2/.github/workflows/ci.yml)。完整源码包还包含引擎和帧时间采集组件的对应源码。安装包对比和 ARM64 隔离测试见[测试说明](tests/README.md)。

## 来源与许可

龙频集成版按 [GNU GPL 第 3 版](LICENSE) 分发。FAS-rs 保留上游的[版权声明](module/fas/NOTICES)和[许可](module/fas/LICENSE)。详见[来源与署名](NOTICE.md)及[发布记录](PROVENANCE.md)。
