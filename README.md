# Soc 智能龙频

**Soc 智能龙频是 [Soc-Freqcap](https://github.com/Mess1on/Soc-Freqcap) 的二改融合版**，融合了 **2.3 正式版的日用方案**和 **2.5 Beta 6（2.5B6）的深睡功能**，后由 [mryi66](https://github.com/mryi66) 修复了部分 Bug。

本仓库提供 Android ARM64 Root 模块及其源码，包含模块 WebUI、首页图标、分应用档位和深睡配置。上游控制端 APK 另见上游项目。

交流群：1032437825

## 下载

**[下载 Soc 智能龙频 · CPU 动态封顶修复版](https://github.com/mryi66/socfreq-dragonfreq/releases/download/v2.5-beta6-dragonfreq-async-fix/socfreq-dragonfreq-async-fix.zip)** · [本次更新说明](https://github.com/mryi66/socfreq-dragonfreq/releases/tag/v2.5-beta6-dragonfreq-async-fix) · [历史版本](https://github.com/mryi66/socfreq-dragonfreq/releases)

本版沿用 V2.5 Beta6（25014）和模块 ID `soc_freqcap`。在 KernelSU 管理器中选择下载的 ZIP 即可安装。升级前建议先导出参数，直接覆盖旧版，安装后重启。请勿先卸载，卸载会清除模块数据。

## 本次修复

- 修复亮屏低载后，负载升高时 CPU 上限仍可能停在约 1 GHz 或中间档的问题。守护进程会按簇复核异步写入结果，避免把写入前的旧读数误判为厂商限频。
- 同一轮巡检不再重复统计旧读数。关闭动态封顶或使用智能模式时，如果系统未采用目标上限，守护进程会延后重试，减少无效写入。
- 应用分类上限按可用频点向下对齐，分应用专属档增加有限次数的回读检查。保留厂商更低的限制和上一版的闹钟深睡修复。

省电模式仍会在静置时将频率上限降至 960 MHz 附近。在部分设备上，首页会显示 1.00 GHz。这里显示的是允许的最高频率，实际运行频率可以更低。

**已知限制**　目前仅完成离线验证。在模拟上限延迟数秒才生效的情况下，退出专属档或切换应用分类后仍可能停留在旧上限。

## 构建和验证

需要 Python 3.9+ 和 Zig 0.17.1（已用此版本构建）；运行回归还需宿主机 GCC。构建过程使用仓库内的 C 依赖，无需联网下载。

```sh
python tools/build.py
python tests/run_regression.py
python tests/run_caps_regression.py
```

如果 Zig 未加入 PATH，用 `python tools/build.py --zig <zig-executable>` 指定位置。安装包候选生成在 `dist/socfreq-dragonfreq-arm64-review.zip`，原 ZIP 未修改。回归用桩模拟 Android 前台信号和 CPU 策略，不代表已完成真机刷入验证。

## 来源与许可

本项目按 GPL-3.0 发布，许可证见 [LICENSE](LICENSE)。原署名和上游来源见 [NOTICE.md](NOTICE.md)，文件来源和修改记录见 [PROVENANCE.md](PROVENANCE.md)。
