# 文件来源与发布差异

- 版本沿革：本项目是 Soc-Freqcap 的二改融合版，融合了 2.3 正式版的日用方案与 2.5 Beta 6（2.5B6）的深睡功能，后由 [mryi66](https://github.com/mryi66) 修复了部分 Bug。
- 输入：`Soc智能龙频_游戏前台交还修复.zip`，SHA-256 `333122f4273a245757a74fd96be57b562ce95fe04c672e94a06ae04bbdb4d176`，模块版本 V2.5 Beta6 (`25014`)。
- 上游对照：[Mess1on/Soc-Freqcap@3c96813](https://github.com/Mess1on/Soc-Freqcap/tree/3c9681321281d8c557fe490e3651cd82030c79ff)。输入 ZIP 的 37 个文件中，31 个与该提交同路径 blob 完全一致。其余为 `customize.sh`、`module.prop`、`socfreq.conf`、`socfreqd`、`webroot/api.sh` 和 `webroot/index.html`。字节差异不等同于历史基线或授权证明；上游许可变更的生效范围见原 `NOTICE.md`。
- 闹钟深睡误判修复包：`Soc智能龙频_闹钟深睡误判修复.zip`，SHA-256 `f97fde90265fc297ec05fd9e80a71044433c25ffe5871726a207b5b7132df81e`。与上述输入相比，仅更新 `scripts/deep_sleep.sh`；仓库中的对应脚本从该包原样同步，模块版本和守护程序保持不变。
- [闹钟修复版源码](https://github.com/mryi66/socfreq-dragonfreq/tree/d9686cb2ea585bf52c174f4ae02adc88f9479ef5) 中的守护程序与该版 ZIP 对应，原构建的 `socfreqd` 的 SHA-256 为 `00a8fb34bfc2fcf3bdaee2b3cf8c9b4da13bad76732a06abc560e557de66fe49`。
- 本次发布的 `Soc智能龙频_异步回读重复计数与退避修复.zip` 在闹钟修复包上只更新了根目录的 `socfreqd`。其余 36 个文件内容及全部文件权限保持一致。附件名为 `socfreq-dragonfreq-async-fix.zip`，SHA-256 为 `28d571cd1b6a0c2f95188eb7e28ddb0837b8d6093e22711fc337ff3a23d1a1c7`。
- 本版 `src/socfreqd.c` 更新了 CPU 上限的异步回读、重复采样处理、失败退避及分类频点对齐。用 Zig 0.17.1 运行 `python tools/build.py`，重编的 `dist/socfreqd` 与本次发布包内的守护程序逐字节一致，SHA-256 为 `16aee01c01011d3f6dad2d099736b7d3b10a1ac5dd560aac0b2f610590086755`。
- `adapt.c`、`adapt.h`、`appinfo.c`、`icon.c`、musl 属性兼容层源码及其 `sys/system_properties.h` 与上述上游提交的相应 blob 核对一致。`LICENSE` 和 `NOTICE.md` 也逐字节比对通过。
- `src/log_tzcode/` 以该版本使用的 tzcode 为基础，保留附带的许可。`third_party/zlib/` 是 [zlib 1.3.1](https://github.com/madler/zlib/tree/51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf) 的构建所需文件子集，保留 zlib 许可。
- 公开版打包调整：更新模块描述并保留上游署名；移除指向上游的 `updateJson` 与 WebUI 赞赏卡片；新增可移植构建脚本、说明和离线回归。因此公开源码构建的 ZIP 与发布附件的资源和元数据有差异，复核守护程序时请比较解压后的 `socfreqd`。
