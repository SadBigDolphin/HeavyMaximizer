# Heavy Maximizer

Melancholy Dolphin · v0.1.1-r2 · Windows x64 · VST3 / Standalone

Heavy Maximizer 是一款单声道和立体声母带响度最大化器。用 **Gain** 推高响度，用 **Ceiling** 设定真峰值上限，再用 **Character** 调节软削波和前瞻限制器各自承担的峰值处理量。

**[下载 Windows x64 发行包](https://github.com/SadBigDolphin/HeavyMaximizer/releases/download/v0.1.1-r2/HeavyMaximizer-0.1.1-r2-Windows-x64.zip)** · [使用说明](effect_plugins/HeavyMaximizer/README.md) · [宿主参数](effect_plugins/HeavyMaximizer/parameters.json)

![Heavy Maximizer 的响度表、六秒波形与增益衰减曲线](docs/HeavyMaximizer.png)

## 安装

解压发行包，将完整的 `Heavy Maximizer.vst3` 文件夹复制到 `C:\Program Files\Common Files\VST3\`，在宿主中重新扫描插件。也可以运行 `Heavy Maximizer.exe`，使用音频设备输入试听。首次运行独立版时请先降低监听音量，避免麦克风和扬声器形成反馈。

## 第一次使用

1. 在母带链末端插入插件，保持 **Ceiling −1.00 dBTP**。循环播放最密集的一段，逐步增加 Gain，观察输出 LUFS-S 和 MAX GR。
2. 从 **Clean** 开始，逐渐把 Character 推向 **Heavy**。听军鼓起音是否清楚、底鼓之后的人声是否下沉。播放稳定段落至少 3 秒后，点击 **MATCH** 锁定响度补偿，用 **DRY** 对比原声。
3. 想根据目标响度寻找起点时，设定 **Target** 并点击 **LEARN**。插件分析 1 至 12 秒的片段，显示增益建议。点击 **APPLY** 才会更新 Gain。
4. 退出试听，点击 **RESET** 清除计量历史，完整播放一遍。用 LUFS-I 和 MAX TP 检查全曲，导出后复测最终文件。

## 过采样与真峰值

软削波可选 **Off、4×、8×、16×**，新实例默认 Off，已有工程保留原设置。Off 使用宿主采样率，重度削波时可能增加混叠。真峰值保护始终独立运行，切换倍率时延迟不变。48 kHz 下插件报告 1,176 个采样的延迟，约 24.5 ms。

宿主中的 **Oversampling** 保留旧版倍率映射。**Oversampling Enabled** 控制是否启用该倍率，加载旧工程时默认开启。

## 从源码构建

安装 Visual Studio 2026 的 C++ 桌面开发工具和 CMake。将 [JUCE](https://github.com/juce-framework/JUCE) 9.0.7 源码放在仓库根目录的 `JUCE/` 下，或在配置时指定 `-DJUCE_SOURCE_DIR="D:/path/to/JUCE"`。在仓库根目录的同一 PowerShell 会话中执行以下命令。

```powershell
./Enter-DevShell.ps1
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target HeavyMaximizer_VST3 HeavyMaximizer_Standalone HeavyChecks HeavyHost --parallel 1 -- /nr:false
```

成品位于 `build/effect_plugins/HeavyMaximizer/HeavyMaximizer_artefacts/Release/`。运行 [HeavyChecks 和 HeavyHost](effect_plugins/HeavyMaximizer/README.md#开发与测试) 可检查参数映射、状态恢复、音频处理和实际 VST3 加载。已使用 JUCE 测试宿主验证，尚未在 FL Studio 中实机验证。
