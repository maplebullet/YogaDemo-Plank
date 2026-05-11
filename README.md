# YogaDemo-Plank 平板支撑计时上位机

这是一个基于 Qt6 C++ 的压力垫平板支撑计时 demo。程序从串口或本地日志文件读取 40x40 压力矩阵，绘制 2D 压力热力图，并接入 GroupNorm CNN-TCN ONNX 模型识别 `empty / transition / plank_hold` 三类动作状态，最终统计有效平板支撑时间。

## 当前成果

- 支持串口实时采集和本地压力帧日志回放。
- 支持 `40 x 40 = 1600` 点压力矩阵解析。
- 接入 `plank_timer_cnn_tcn.onnx` 和 `plank_timer_cnn_tcn.onnx.data`。
- 使用 ONNX Runtime 在 Qt C++ 中完成模型推理。
- 模型输入为 `[1, 60, 1, 40, 40]`。
- 模型输出为 `[1, 60, 3]`。
- 输出三类标签固定为：

```text
0 = empty
1 = transition
2 = plank_hold
```

- 对每一帧三个 logits 做 softmax，得到三类概率。
- UI 状态不再只看最后一帧，而是取最近 20 帧平均概率判断当前显示状态。
- 计时逻辑使用 60 帧概率序列回溯开始帧和结束帧，减少模型识别滞后造成的计时偏差。
- 热力图显示链路和模型输入链路已经拆开，优化热力图显形不会影响模型判断。

## 运行环境

本项目使用：

- Qt 6.8.3 MSVC2022 64bit
- CMake
- MSVC 2022
- ONNX Runtime Windows x64 1.25.1

当前 CMake 中配置的 ONNX Runtime 路径是：

```text
D:/onnxruntime-win-x64-1.25.1
```

如果你的 ONNX Runtime 放在其他目录，需要修改 [CMakeLists.txt](./CMakeLists.txt) 中的：

```cmake
D:/onnxruntime-win-x64-1.25.1/lib/onnxruntime.lib
D:/onnxruntime-win-x64-1.25.1/include
D:/onnxruntime-win-x64-1.25.1/lib/onnxruntime.dll
```

## 模型文件

模型文件放在项目根目录：

```text
plank_timer_cnn_tcn.onnx
plank_timer_cnn_tcn.onnx.data
```

构建后 CMake 会把它们复制到可执行程序目录：

```cmake
add_custom_command(TARGET YogaDemo-Plank POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        D:/onnxruntime-win-x64-1.25.1/lib/onnxruntime.dll
        $<TARGET_FILE_DIR:YogaDemo-Plank>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/plank_timer_cnn_tcn.onnx
        $<TARGET_FILE_DIR:YogaDemo-Plank>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/plank_timer_cnn_tcn.onnx.data
        $<TARGET_FILE_DIR:YogaDemo-Plank>
)
```

程序启动时会优先在应用程序目录查找 `plank_timer_cnn_tcn.onnx`，找不到时再查找当前工作目录。

## 整体数据链路

```mermaid
flowchart LR
    A["串口实时数据 / 本地日志文件"] --> B["LocalFramePlayer / SerialManager"]
    B --> C["FrameParser"]
    C --> D["Preprocessor"]
    D --> E["Heatmap2DWidget 热力图"]
    D --> F["MainWindow 60帧 ring buffer"]
    F --> G["PlankTimerModel ONNX 推理"]
    G --> H["状态机与计时逻辑"]
    H --> I["Qt UI 显示"]
```

## 输入数据格式

### 串口帧

串口有效压力数据为 3200 字节：

```text
1600 个传感器点 * 每点 2 字节 = 3200 字节
```

每个点是小端序：

```cpp
AD = 高字节 * 256 + 低字节
```

对应实现见 [FrameParser.cpp](./FrameParser.cpp)。

### 本地日志文件

本地文件支持如下格式：

```text
[2026-03-30 22:43:40]: 5A 01 95 6C 00 02 FF 0F ...
```

解析逻辑在 [LocalFramePlayer.cpp](./LocalFramePlayer.cpp)。

规则：

- 每行从 `]` 后面开始解析十六进制字节，避免时间戳里的冒号影响解析。
- 如果一行是完整串口帧，长度为 `6 + 3200 = 3206` 字节，则跳过前 6 字节帧头。
- 如果一行已经是纯 payload，长度为 3200 字节，则直接使用。
- 文件回放按 20Hz 播放。
- 回放不会因为检测到“已结束”自动停止，会继续播放到文件末尾，或由用户手动停止。

## 预处理逻辑

预处理代码在 [Preprocessor.cpp](./Preprocessor.cpp)。

这里故意分成两条链路：

### 1. 热力图显示链路

热力图使用 `pressure1600`。

当前显示压力由 AD 值通过近似分段公式转换：

```cpp
displayPressure = (-0.02442f * raw + 100.0f) * 7.5f;
displayPressure = qBound(0.0f, displayPressure, m_maxPressure);
```

默认最大显示压力为 100。

这条链路只负责 UI 显形，不参与模型输入。

### 2. 模型输入链路

模型使用 `norm1600`。

为了和 Python 训练预处理保持一致，当前模型输入使用：

```cpp
pressure = std::max(0.0f, baseline - raw - 30.0f);
pressure = std::min(pressure / 4095.0f, 1.5f);
```

初始化位置在 [mainwindow.cpp](./mainwindow.cpp)：

```cpp
QVector<int> baseline(1600, 4095);
preprocessor->setBaseline(baseline);
preprocessor->setNormDiv(4095.0f);
preprocessor->setNoiseThreshold(30.0f);
preprocessor->setRawMinusBaseline(false);
```

因此当前模型输入顺序为：

```cpp
input[t * 40 * 40 + row * 40 + col]
```

## ONNX 推理逻辑

模型封装在 [PlankTimerModel.h](./PlankTimerModel.h) 和 [PlankTimerModel.cpp](./PlankTimerModel.cpp)。

核心接口：

```cpp
std::vector<float> inferPlankProbs60(const std::vector<float>& input60);
PlankProbSequence inferClassProbs60(const std::vector<float>& input60);
```

其中：

```cpp
input60.size() == 60 * 40 * 40
```

`inferClassProbs60()` 返回三类 60 帧概率：

```cpp
struct PlankProbSequence
{
    bool ok = false;
    std::vector<float> empty;
    std::vector<float> transition;
    std::vector<float> plankHold;
};
```

ONNX 输出 logits 顺序固定为：

```cpp
logits[t * 3 + 0] = empty
logits[t * 3 + 1] = transition
logits[t * 3 + 2] = plank_hold
```

每一帧都会做 softmax：

```cpp
prob_empty      = softmax(logits)[0];
prob_transition = softmax(logits)[1];
prob_plank_hold = softmax(logits)[2];
```

`inferPlankProbs60()` 保留给只需要 `plank_hold` 概率序列的逻辑使用。

## 计时状态机

计时状态机定义在 [mainwindow.h](./mainwindow.h)：

```cpp
enum class TimerState {
    Idle,
    Preparing,
    InPlank,
    Finishing,
    Finished
};
```

UI 显示状态为：

```text
Idle       -> 空置
Preparing  -> 准备/调整中
InPlank    -> 平板计时中
Finishing  -> 结束/离开中
Finished   -> 已结束
```

这里要注意：模型类别 `transition` 不再直接等于“准备中”。

`transition` 的含义由状态机历史决定：

```text
还没有进入过 InPlank:
    transition -> 准备/调整中

已经进入过 InPlank:
    transition -> 结束/离开中
```

也就是说，`transition` 表示的是“动作过渡”，它可能是：

```text
上垫准备 / 调整姿势 / 起身离开 / 结束动作
```

## UI 状态判断

模型输出是 `[1, 60, 3]`，UI 当前状态不使用最后一帧单点判断，而是取最近 20 帧平均概率：

```cpp
avg_empty      = mean(prob_empty[40..59]);
avg_transition = mean(prob_transition[40..59]);
avg_plank      = mean(prob_plank_hold[40..59]);
```

然后取平均概率最大的类别作为当前模型状态。

这样做的原因：

- 最后一帧容易抖动。
- 压力垫数据和模型输出都有短时波动。
- 20 帧对应 20Hz 下约 1 秒，更适合 UI 状态显示。

## 开始计时逻辑

实时逻辑维护：

```cpp
globalFrameIndex
modelFrameBuffer 最近 60 帧
```

采样率为 20Hz，每 10 帧推理一次：

```cpp
sampleRate = 20;
seqLen = 60;
inferStride = 10;
```

也就是每 0.5 秒推理一次。

当连续若干次推理确认窗口末尾为 `plank_hold` 后，进入 `InPlank`。

但开始时间不是用当前时间，而是在 60 帧概率序列里回溯查找第一次连续 `plank_hold` 概率大于阈值的位置：

```cpp
int findPlankStartInWindow(
    const std::vector<float>& probs,
    float threshold = 0.5f,
    int consecutive = 6
);
```

然后：

```cpp
plankStartFrame = windowStartFrame + localStartIndex;
plankStartSec = plankStartFrame / 20.0;
```

这样可以补偿模型刚开始识别时的滞后。

## 结束计时逻辑

退出平板时也不直接用当前时间，而是在最近 60 帧 `plank_hold` 概率里寻找最后一段连续平板的结束位置：

```cpp
int findPlankEndInWindow(
    const std::vector<float>& probs,
    float threshold = 0.5f,
    int consecutive = 6
);
```

最终有效时长使用帧号计算：

```cpp
durationSec = (plankEndFrame - plankStartFrame + 1) / 20.0;
```

当前最小有效时长：

```cpp
minPlankSec = 2.0;
```

## 2D 热力图

热力图实现位于 [Heatmap2DWidget.cpp](./Heatmap2DWidget.cpp)。

绘制思路：

1. 把 40x40 压力点映射到 widget 坐标。
2. 每个压力点先画成一个黑色径向渐变圆。
3. 压力越大，中心 alpha 越高。
4. 再把 alpha 图转换成彩色热力图。

当前颜色表是连续插值，不是硬切 10 档，因此低压力区域也更容易显形，颜色过渡更平滑。

重要原则：

```text
热力图只使用 pressure1600
模型只使用 norm1600
```

所以热力图怎么显形、怎么配色，都不会影响 ONNX 模型判断。

## UI 功能

主窗口代码在 [mainwindow.cpp](./mainwindow.cpp)，界面文件为 [mainwindow.ui](./mainwindow.ui)。

当前 UI 包含：

- 数据源选择：串口实时 / 本地文件
- 本地文件选择按钮
- 2D 压力热力图
- 当前状态
- plank_hold 置信度
- 实时计时
- 最终有效时长
- 压力总和
- 推理帧数
- 模型加载状态

## 文件职责

### [main.cpp](./main.cpp)

Qt 程序入口，创建 `QApplication` 和 `MainWindow`。

### [mainwindow.h](./mainwindow.h) / [mainwindow.cpp](./mainwindow.cpp)

主窗口和业务总控：

- 初始化 UI。
- 初始化串口、本地回放、帧解析、预处理、热力图和模型。
- 维护 60 帧模型输入 ring buffer。
- 每 10 帧触发一次 ONNX 推理。
- 执行动作状态机。
- 计算实时计时和最终有效时长。
- 根据状态机解释 `transition` 的 UI 含义。

### [mainwindow.ui](./mainwindow.ui)

Qt Designer 界面文件，定义主界面控件和布局。

### [FrameParser.h](./FrameParser.h) / [FrameParser.cpp](./FrameParser.cpp)

负责把 3200 字节 payload 解析成 1600 个 AD 值：

```cpp
value = highByte << 8 | lowByte;
```

输出 `MatrixFrame`。

### [Preprocessor.h](./Preprocessor.h) / [Preprocessor.cpp](./Preprocessor.cpp)

负责把原始 AD 值转换为两套数据：

- `pressure1600`：给热力图显示。
- `norm1600`：给 ONNX 模型输入。

这是当前项目里最关键的隔离点。

### [Heatmap2DWidget.h](./Heatmap2DWidget.h) / [Heatmap2DWidget.cpp](./Heatmap2DWidget.cpp)

负责绘制 40x40 压力热力图。

核心流程：

```text
压力点 -> alpha 灰度热源图 -> 彩色映射图 -> QWidget 绘制
```

### [PlankTimerModel.h](./PlankTimerModel.h) / [PlankTimerModel.cpp](./PlankTimerModel.cpp)

ONNX Runtime 模型封装：

- 加载模型。
- 检查输入输出 shape。
- 构造 `[1,60,1,40,40]` 输入。
- 运行 ONNX Runtime。
- 对 `[1,60,3]` 输出做 softmax。
- 返回三类概率序列。

### [LocalFramePlayer.h](./LocalFramePlayer.h) / [LocalFramePlayer.cpp](./LocalFramePlayer.cpp)

本地日志文件回放：

- 加载文本日志。
- 解析每行十六进制字节。
- 支持 3206 字节完整帧和 3200 字节 payload。
- 使用定时器按 20Hz 发出帧数据。

### [serialmanager.h](./serialmanager.h) / [serialmanager.cpp](./serialmanager.cpp)

串口管理：

- 监控串口连接。
- 接收串口数据。
- 输出有效帧 payload。

### [serialworker.h](./serialworker.h) / [serialworker.cpp](./serialworker.cpp)

串口后台工作线程相关逻辑。

### [log.h](./log.h) / [log.cpp](./log.cpp)

日志辅助模块。

### [CMakeLists.txt](./CMakeLists.txt)

项目构建配置：

- 查找 Qt6。
- 添加所有源文件。
- 链接 Qt Widgets、Qt SerialPort 和 ONNX Runtime。
- 配置 ONNX Runtime include 路径。
- 构建后复制 `onnxruntime.dll`、模型和外部数据文件。

## 使用方式

### 1. 打开项目

使用 Qt Creator 打开：

```text
CMakeLists.txt
```

选择 Qt 6.8.3 MSVC2022 64bit kit。

### 2. 确认 ONNX Runtime 路径

确认本地存在：

```text
D:\onnxruntime-win-x64-1.25.1
```

如果路径不同，修改 [CMakeLists.txt](./CMakeLists.txt)。

### 3. 构建运行

在 Qt Creator 中执行：

```text
Configure -> Build -> Run
```

### 4. 本地文件回放

1. 数据源选择“本地文件”。
2. 点击“选择文件”。
3. 选择压力帧日志。
4. 点击“开始测试”。
5. 程序按 20Hz 回放数据，绘制热力图并进行模型推理。

### 5. 串口实时采集

1. 数据源选择“串口实时”。
2. 确认设备串口连接。
3. 点击“开始测试”。
4. 程序接收实时压力帧并进行计时。

## 关键设计说明

### 为什么不用最后一帧判断 UI 状态？

因为模型输出 `[1,60,3]` 是一个序列输出，最后一帧容易受瞬时抖动影响。

当前 UI 使用最近 20 帧平均概率：

```text
更稳定，符合人的观察感受，也不会频繁跳状态。
```

### 为什么热力图优化不能影响模型？

热力图是给人看的，模型输入是给 ONNX 推理用的。两者目标不同：

```text
热力图：希望小压力也能显形，颜色连续好看。
模型：必须严格对齐训练时 Python 预处理。
```

所以当前代码里拆成：

```text
pressure1600 -> 热力图
norm1600     -> 模型
```

### 为什么本地回放结束判断后不停止？

本地文件常用于调试整段数据。如果检测到一次平板结束就停止回放，会看不到后续帧、后续热力图和状态变化。

因此现在逻辑是：

```text
计时状态可以进入“已结束”
但文件回放继续到文件末尾
```

## 常见问题

### 1. UI 显示“ONNX Runtime: 未就绪”

检查：

- `plank_timer_cnn_tcn.onnx` 是否在程序目录或项目根目录。
- `plank_timer_cnn_tcn.onnx.data` 是否和 `.onnx` 在同一目录。
- `onnxruntime.dll` 是否在可执行程序目录。
- [CMakeLists.txt](./CMakeLists.txt) 中 ONNX Runtime 路径是否正确。

### 2. 热力图有显示，但模型判断不对

优先检查模型输入链路，而不是热力图：

- `baseline` 是否为 4095。
- `noiseThreshold` 是否为 30。
- `normDiv` 是否为 4095。
- 是否使用 `baseline - raw`。
- 模型输入顺序是否为 `t * 40 * 40 + row * 40 + col`。

### 3. 本地文件无法加载

检查每行是否包含合法十六进制字节，并且有效长度是：

```text
3200 字节 payload
或
3206 字节完整帧
```

### 4. 状态里为什么出现“结束/离开中”？

因为模型的 `transition` 不是单一“准备中”，它表示动作过渡。

如果用户已经进入过平板，之后再出现 `transition`，更合理的解释是：

```text
结束动作 / 起身离开 / 离垫过渡
```

## 后续可优化方向

- 增加模型输入和三类概率曲线调试面板。
- 增加本地回放暂停、倍速、拖动进度条。
- 增加一键导出 CSV，保存每帧概率、状态和计时结果。
- 支持从文件读取 baseline，而不是固定 4095。
- 增加自动校准空垫 baseline。
- 增加多段平板支撑统计，而不是只统计一次。
