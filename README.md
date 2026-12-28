# starlight

**A living playground for sound collage · 声音拼贴的有机游乐场**

[中文说明](#中文说明) | [English](#english)

---

## 中文说明

`starlight` 是一款基于 **C++17 / JUCE 8 / CMake** 构建的跨平台（**macOS Apple Silicon ARM64** & **Windows x64**）VST3 与独立版（Standalone）创意音频乐器。它结合了多通道离线循环切片、调性感知后台拉伸/移调缓存、确定性随机重组、排他性接力回放引擎（Exclusive Relay）、双轨道创意 LFO 以及 **Sonic Organism（声音有机体）** 空间交互界面，帮助音乐制作人快速从本地采样库中碰撞出充满律动与灵感的新乐句。

### 核心特性

- **双平台原生发布**：支持 **macOS 14+ (Apple Silicon ARM64)** 与 **Windows 10/11 (x64)**，均提供 `VST3` 插件与 `Standalone` 独立版。
- **1–8 路动态声源 & 智能采样库**：
  - 递归扫描本地 `WAV` / `AIFF` / `FLAC` 目录并持久化索引。
  - **二维离线分类引擎**：区分采样形态（`Loop` / `Phrase` / `One-shot`）与声音分类（`旋律` / `鼓组` / `纹理` / `FX`），严格过滤误混的 One-shot。
  - **快速探索（Quick Explore）& 自定义组合（Custom Mix）**：一键随机加载采样组合，支持按分类与数量自由配比，播放中无缝在下一小节边界切换。
- **Sonic Organism 星空交互画布**：
  - **Gravity（引力权重）**：声源球到中心碰撞核的距离实时决定 `Gravity` 接力模式下的被选中概率（与音量、声像独立）。
  - **Collision（碰撞重组）**：播放中无需暂停即可即时触发确定性切片序列重组，保留已锁定元素。
  - **Random Start（随机起点）**：默认每步从循环内不同有效切片随机切入并自动跳过静音段，告别呆板的固定起点。
  - **Freeze（冻结锁定）**：支持全局 Seed、单声源、单个切片步骤独立锁定。
  - **Orbital LFO 1 & 2**：支持拖拽连线调制声源权重、接力速率、滤波、门限等参数。
- **音乐性回放与接力引擎**：
  - **调性与速度同步**：文件名优先识别 Key 与 BPM，支持单轨手动校正调性、一键对齐整池调性、`-1 / 0 / +1 Oct` 八度切换、Major/Minor 相对大小调自动对齐；内置立体声相位锁定 WSOLA 拉伸与 RMS 响度平衡（鼓组与 FX 保持原调不受移调影响）。
  - **节奏与留白**：支持 22 种标准/三连音/附点时值、Swing、Gate、Groove Accent 重音律动，以及 **全局 Density（密度 / 留白）**，下拉即可保留重拍骨架并自动留出呼吸休止拍。
  - **排他接力 / 复音模式**：支持 `Round-Robin` / `Random` / `Gravity` 路由，以及 `Choke` 硬切与 `Micro-XFade (3–10 ms)` 平滑过渡。
- **切片序列、变体与导出**：
  - 底部连续波形 **切片序列（Slice Sequence）**、**A/B/C/D 变体快照**、线性 **Precision Mode** 精细编辑。
  - 支持离线导出 24-bit WAV 音频与切片事件 MIDI（`Note = 36 + Lane * 8 + (Slice % 8)`）。
- **双语与双主题持久化**：
  - 内置 **中 / 英** 双语切换与 **Dark（深色星空）/ Light（浅色陶瓷）** 主题切换，自动持久化保存，重启 DAW 不丢失。
  - 内置开源字体 `Inter` 与 `Source Han Sans SC (Noto Sans SC)`（SIL OFL 1.1），无需依赖系统字体。

### 安装方式

从本仓库的 [Releases](../../releases) 页面下载对应平台的压缩包：

#### macOS (Apple Silicon ARM64)
1. 解压 `starlight-v1.0.0-macos-arm64.zip`。
2. 将 `starlight.vst3` 复制到：
   ```bash
   cp -R starlight.vst3 ~/Library/Audio/Plug-Ins/VST3/
   ```
3. 将 `starlight.app` 拖入 `/Applications/` 即可独立运行。
4. 如遇 macOS Gatekeeper 拦截（本地 Ad-hoc 签名），可执行：
   ```bash
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/starlight.vst3 /Applications/starlight.app
   ```

#### Windows (x64)
1. 解压 `starlight-v1.0.0-windows-x64.zip`。
2. 将 `starlight.vst3` 文件夹复制到：
   ```text
   C:\Program Files\Common Files\VST3\
   ```
3. 在 DAW 中重新扫描 VST3 插件即可使用；也可直接双击 `starlight.exe` 独立运行。

### 从源码构建

先将 JUCE `8.0.9` 克隆至 `external/JUCE`：

```bash
git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git external/JUCE
```

**macOS (ARM64)**：
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target starlight_VST3 starlight_Standalone starlight_tests -j$(sysctl -n hw.ncpu)
ctest --test-dir build --output-on-failure
```

**Windows (MSVC x64)**：
```powershell
cmake -B build -A x64
cmake --build build --config Release --target starlight_VST3 starlight_Standalone starlight_tests -j 4
ctest --test-dir build -C Release --output-on-failure
```

---

## English

`starlight` is a cross-platform (**macOS Apple Silicon ARM64** & **Windows x64**) VST3 instrument and Standalone app built with **C++17, JUCE 8, and CMake**. It combines multi-lane offline loop slicing, key-aware background time-stretch/pitch-shift caching, deterministic randomization, an exclusive Relay playback arbiter, two tempo-synchronized orbital LFOs, and the **Sonic Organism** spatial interface.

### Key Features

- **Native macOS ARM64 & Windows x64**: Ships as both `VST3` plugin and `Standalone` app on macOS 14+ (Apple Silicon) and Windows 10/11 (x64).
- **1–8 Active Source Lanes & Smart Sample Library**:
  - Recursive local `WAV`, `AIFF`, and `FLAC` folder scanning with persistent XML indexing.
  - **2D Offline Classifier**: Separates Sample Type (`Loop` / `Phrase` / `One-shot`) from Sound Category (`Melodic` / `Drums` / `Texture` / `FX`) to keep one-shots out of melodic loop pools.
  - **Quick Explore & Custom Mix**: One-click sample set loading with single-filter exploration or custom per-category compositions, seamlessly quantized to the next bar boundary during playback.
- **Sonic Organism Spatial Canvas**:
  - **Gravity**: Distance to the central Collision Nucleus sets selection probability in `Gravity` (`Pool-Weighted`) Relay mode without altering Gain or Pan.
  - **Live Collision**: Trigger instant deterministic re-collaging while transport is running—no need to stop playback.
  - **Random Start**: Picks deterministic randomized slice starts across the full loop while skipping silent slices automatically.
  - **Freeze**: Independent lock scopes for Global Seed, Source Lanes, and individual Sequence Steps.
  - **Orbital LFO 1 & 2**: Drag-and-drop modulation routing to Source Weight, Relay Rate, Filter, Gate, and more.
- **Musical Relay & DSP Engine**:
  - **Key & Tempo Sync**: Filename-first Key/Mode and BPM detection, per-sample Key override, one-click Pool Key alignment, `-1 / 0 / +1 Oct` shift, stereo phase-locked WSOLA time-stretching, and RMS loudness balancing (Drums & FX remain unpitched).
  - **Rhythm & Rests**: 22 Straight / Triplet / Dotted musical divisions, Swing, Gate (`1–100%`), Groove Accent, and **Global Density / Rest** to open breathing rhythmic space while keeping downbeats anchored.
  - **Exclusive Relay / Polyphonic Modes**: `Round-Robin`, `Random`, and `Gravity` routing with strict `Choke` or smooth `Micro-XFade (3–10 ms)`.
- **Slice Sequence, Variations & Export**:
  - Continuous real-waveform **Slice Sequence**, **A/B/C/D Variation** slots, and an expandable linear **Precision Mode**.
  - Offline 24-bit WAV rendering and slice-event MIDI export (`Note = 36 + Lane * 8 + (Slice % 8)`).
- **Bilingual UI & Dark/Light Themes (Persisted)**:
  - Instant **English / 中文** and **Dark / Light** theme switching, automatically persisted across restarts.
  - Bundled open-source `Inter` and `Source Han Sans SC (Noto Sans SC)` fonts (SIL OFL 1.1) with unified mixed-script baseline rendering.

### Installation

Download the archive for your OS from the [Releases](../../releases) page:

#### macOS (Apple Silicon ARM64)
1. Extract `starlight-v1.0.0-macos-arm64.zip`.
2. Copy `starlight.vst3` into your user VST3 folder:
   ```bash
   cp -R starlight.vst3 ~/Library/Audio/Plug-Ins/VST3/
   ```
3. Drag `starlight.app` into `/Applications/` for standalone use.
4. If macOS Gatekeeper flags the ad-hoc signed bundle, run:
   ```bash
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/starlight.vst3 /Applications/starlight.app
   ```

#### Windows (x64)
1. Extract `starlight-v1.0.0-windows-x64.zip`.
2. Copy the `starlight.vst3` folder to:
   ```text
   C:\Program Files\Common Files\VST3\
   ```
3. Rescan plugins in your DAW, or launch `starlight.exe` directly.

### Building from Source

Clone JUCE `8.0.9` into `external/JUCE`:

```bash
git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git external/JUCE
```

**macOS (ARM64)**:
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target starlight_VST3 starlight_Standalone starlight_tests -j$(sysctl -n hw.ncpu)
ctest --test-dir build --output-on-failure
```

**Windows (MSVC x64)**:
```powershell
cmake -B build -A x64
cmake --build build --config Release --target starlight_VST3 starlight_Standalone starlight_tests -j 4
ctest --test-dir build -C Release --output-on-failure
```

### Documentation & Licenses

- [Architecture & Threading Model](docs/ARCHITECTURE.md)
- [Parameters & Creative Mapping](docs/PARAMETERS.md)
- Bundled fonts (`Inter` and `Noto Sans SC / Source Han Sans SC`) are licensed under the **SIL Open Font License 1.1** (see `assets/fonts/*-OFL.txt`).
