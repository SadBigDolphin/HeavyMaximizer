# Heavy Maximizer 0.1.1

**v0.1.1-r2** · 新实例的过采样默认 **Off**。软削波仍可切换到 4×、8× 或 16×。关闭过采样时真峰值保护仍然有效。加载已有工程会恢复原有设置，切换档位不改变插件延迟。

Melancholy Dolphin · Windows x64 · VST3 / Standalone

用于母带末端的单声道和立体声响度最大化器。将完整的 `Heavy Maximizer.vst3` 文件夹复制到 `C:\Program Files\Common Files\VST3\`，在 FL Studio 的插件管理器中重新扫描，然后在母带末端插入 **Heavy Maximizer**。独立版使用音频设备输入，首次运行请先降低监听音量，避免麦克风与扬声器形成反馈。

## 快速试听

1. 保持 Ceiling 为 −1 dBTP，循环播放密集的副歌。向上推 Gain，观察 OUT LUFS-S 和 MAX GR。双击旋钮可恢复默认值，点击数值可输入。
2. 从 Clean 开始，在 50% 左右听鼓点，再试 Heavy。Character 提高短峰软削波的占比，并在自动释放下加快孤立瞬态的恢复。持续低频会收紧削波预算。0% 完全关闭软削波。
3. 播放稳定段落至少 3 秒再点 MATCH，锁定当前输入和输出的短时响度差。用 DRY 在对齐的原声和处理结果之间切换。再点 MATCH 退出。调整 Gain 后可退出再开启，重新匹配。
4. DELTA 试听推动之后被改变的部分，可能很响。试听路径有采样峰值钳位，强削波时差分可能失真。粉色 MONITOR 提示表示正在试听。表头始终测量正常母带路径。关闭界面或重载工程会退出试听，宿主报告离线渲染时强制输出正常母带。实时录音前请手动退出试听。
5. RESET 清除计量历史，保留处理参数和包络。整曲从头播放后读 LUFS-I，导出后复测最终文件。

## Learn

先选 Target，在有代表性的段落点 LEARN。录制 1 至 12 秒，播放中按 STOP 提前结束，或等 12 秒自动分析。后台用同一段声音试算多个固定 Gain，显示建议值、预计响度、限制器最大衰减和邻近增益每增加 1 dB 的响度变化。APPLY 只更新 Gain，宿主自动化可能随后覆盖它。

分析期间不改变声音。样本过短、静音或迭代结果偏离目标超过约 0.35 LU 时不会提供 Apply。改变 Character、Ceiling、目标或高级设置后需要重新分析。短选段结果不能代替整曲测量。

## 读数和高级调节

- 上方两侧为输入和输出的短时及整段响度。LUFS-S 使用最近 3 秒，启动时先显示已有时长。LUFS-I 使用 K 加权、400 ms 块、100 ms 步进、绝对与相对门限，门限统计按 0.1 LU 分箱。
- 六秒轨迹中，暗粉色是推动后的输入，浅色是输出。细白线是削波量，红线是动态限制量，向下代表衰减增加。MAX GR 是两级动态衰减的最大合计，未叠加削波量。MAX TP 记录正常母带输出测得的最高真峰值。
- Release 手动控制恢复时间，开启 Auto 后作为自适应基准。Lookahead 为主限制级提供 1 至 20 ms 预判。Stereo Link 100% 使左右共用衰减，降低可减少单侧瞬态对另一侧的影响。最后的保护级始终联动。
- Oversampling 可选 Off（默认）、4×、8× 或 16×。Off 让软削波按宿主采样率工作，仍然保留真峰值保护。重度削波时关闭过采样可能增加混叠。切换时会短暂交叉淡化，延迟不变。
- 宿主自动化沿用原有 Oversampling 倍率映射（0、0.5、1 分别对应 4×、8×、16×）。新增的 Oversampling Enabled 控制开关，0 为 Off，1 为启用上次选择的倍率。旧工程默认启用。
- 独立的真峰值检测和复测各使用 8 相、192 抽头窗函数插值。保护级预留约 0.17 dB 余量。报告延迟固定为 20 ms 主前瞻预算、2 ms 保护缓冲加 120 个采样，两个时间项分别向上取整。48 kHz 延迟 1176 个采样，约 24.5 ms。
- 真峰值是插值估计，极端信号可能因测量滤波器而有差异。上限针对正常输出，不涵盖旁通、试听、后级增益、重采样或有损编码。请按实际交付链复测。此版本未经过 EBU 认证或 FL Studio 实机验证。

## 开发与测试

参数顺序、名称、默认值及范围见同目录的 [parameters.json](parameters.json)。构建需要 Visual Studio 2026 的 C++ 桌面开发工具、CMake 和 [JUCE](https://github.com/juce-framework/JUCE) 9.0.7。将 JUCE 源码放在仓库根目录的 `JUCE/` 下，在仓库根目录的同一 PowerShell 会话中运行下列命令。

```powershell
./Enter-DevShell.ps1
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target HeavyMaximizer_VST3 HeavyMaximizer_Standalone HeavyChecks HeavyHost --parallel 1 -- /nr:false
$root = "build/effect_plugins/HeavyMaximizer"
$manifest = "effect_plugins/HeavyMaximizer/parameters.json"
& "$root/Release/HeavyChecks.exe" $manifest $root
& "$root/HeavyHost_artefacts/Release/HeavyHost.exe" "$root/HeavyMaximizer_artefacts/Release/VST3/Heavy Maximizer.vst3" $manifest
```

HeavyChecks 可选第三个参数为相对工作区根目录的立体声 WAV 文件路径。测试将用 +12 dB Gain、55% Character、−1 dBTP Ceiling 渲染 24 位 HeavyMaster.wav，写至第二个参数指定的构建目录。测试还会生成 HeavyMaximizer.png 界面截图。HeavyHost 通过 JUCE VST3 宿主扫描实际产物并检查参数、状态、处理和界面。
