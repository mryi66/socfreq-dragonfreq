# Soc 智能龙频：游戏前台交还修复

基于 [Soc-Freqcap](https://github.com/Mess1on/Soc-Freqcap) 的 Android ARM64 Root 限频模块，保留模块 WebUI、首页图标、分应用档位和深睡配置。本版源自 V2.5 Beta6 的游戏前台交还修复包。仓库仅包含 Root 模块及其源码；上游控制端 APK 另见上游项目。

## 这版修复

- 键盘或 WebView 短暂接管焦点时，仍可根据窗口状态识别可见的前台游戏。
- 游戏离开时按原配置保留交还宽限；返回游戏会重置计时，超时后恢复普通或分应用限频档位。
- 发现或覆盖 CPU 策略时清理运行时字段，避免遗留值影响策略应用。

## 构建和验证

需要 Python 3.9+ 和 Zig 0.17.1（已用此版本构建）；运行回归还需宿主机 GCC。构建过程使用仓库内的 C 依赖，无需联网下载。

```sh
python tools/build.py
python tests/run_regression.py
```

如果 Zig 未加入 PATH，用 `python tools/build.py --zig <zig-executable>` 指定位置。安装包候选生成在 `dist/socfreq-dragonfreq-arm64-review.zip`，原 ZIP 未修改。回归用桩模拟 Android 前台信号和 CPU 策略，不代表已完成真机刷入验证。

## 来源与许可

本项目按 GPL-3.0 发布，许可证见 [LICENSE](LICENSE)。原署名和上游来源见 [NOTICE.md](NOTICE.md)，文件来源和修改记录见 [PROVENANCE.md](PROVENANCE.md)。
