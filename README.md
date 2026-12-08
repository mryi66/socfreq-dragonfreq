# Soc 智能龙频

**Soc 智能龙频是 [Soc-Freqcap](https://github.com/Mess1on/Soc-Freqcap) 的二改融合版**，融合了 **2.3 正式版的日用方案**和 **2.5 Beta 6（2.5B6）的深睡功能**，后由 [mryi66](https://github.com/mryi66) 修复了部分 Bug。

本仓库提供 Android ARM64 Root 模块及其源码，包含模块 WebUI、首页图标、分应用档位和深睡配置。上游控制端 APK 另见上游项目。

交流群：1032437825

## 下载

[下载 Soc智能龙频_闹钟深睡误判修复.zip](https://github.com/mryi66/socfreq-dragonfreq/releases/download/v2.5-beta6-dragonfreq-alarm-fix/socfreq-dragonfreq-alarm-fix.zip)

## 构建和验证

需要 Python 3.9+ 和 Zig 0.17.1（已用此版本构建）；运行回归还需宿主机 GCC。构建过程使用仓库内的 C 依赖，无需联网下载。

```sh
python tools/build.py
python tests/run_regression.py
```

如果 Zig 未加入 PATH，用 `python tools/build.py --zig <zig-executable>` 指定位置。安装包候选生成在 `dist/socfreq-dragonfreq-arm64-review.zip`，原 ZIP 未修改。回归用桩模拟 Android 前台信号和 CPU 策略，不代表已完成真机刷入验证。

## 来源与许可

本项目按 GPL-3.0 发布，许可证见 [LICENSE](LICENSE)。原署名和上游来源见 [NOTICE.md](NOTICE.md)，文件来源和修改记录见 [PROVENANCE.md](PROVENANCE.md)。
