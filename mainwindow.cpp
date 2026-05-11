#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "Heatmap2DWidget.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QTextStream>
#include <QVBoxLayout>
#include <QtGlobal>
#include <algorithm>

namespace {
constexpr int kSampleRate = 20;
constexpr int kSeqLen = 60;
constexpr int kPointCount = 40 * 40;
constexpr int kInferStride = 10;
constexpr float kPlankThreshold = 0.5f;
constexpr int kConfirmInferCount = 2;
constexpr int kConsecutiveFrames = 6;
constexpr double kMinPlankSec = 2.0;
constexpr int kStateAverageFrames = 20;

enum class ModelClass {
    Empty,
    Transition,
    PlankHold
};

QString findModelPath()
{
    const QString fileName = QStringLiteral("plank_timer_cnn_tcn.onnx");
    const QString appPath = QCoreApplication::applicationDirPath() + QDir::separator() + fileName;
    if (QFileInfo::exists(appPath)) {
        return appPath;
    }

    const QString cwdPath = QDir::currentPath() + QDir::separator() + fileName;
    if (QFileInfo::exists(cwdPath)) {
        return cwdPath;
    }

    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(fileName);
}

int findPlankStartInWindow(const std::vector<float> &probs,
                           float threshold = kPlankThreshold,
                           int consecutive = kConsecutiveFrames)
{
    int count = 0;
    for (int i = 0; i < int(probs.size()); ++i) {
        if (probs[i] >= threshold) {
            ++count;
            if (count >= consecutive) {
                return i - consecutive + 1;
            }
        } else {
            count = 0;
        }
    }
    return -1;
}

int findPlankEndInWindow(const std::vector<float> &probs,
                         float threshold = kPlankThreshold,
                         int consecutive = kConsecutiveFrames)
{
    int count = 0;
    int lastEnd = -1;
    for (int i = 0; i < int(probs.size()); ++i) {
        if (probs[i] >= threshold) {
            ++count;
            if (count >= consecutive) {
                lastEnd = i;
            }
        } else {
            count = 0;
        }
    }
    return lastEnd;
}

float meanRecentFrames(const std::vector<float> &probs)
{
    if (probs.empty()) {
        return 0.0f;
    }

    const int end = int(probs.size());
    const int start = std::max(0, end - kStateAverageFrames);
    float sum = 0.0f;
    for (int i = start; i < end; ++i) {
        sum += probs[size_t(i)];
    }
    return sum / float(end - start);
}

ModelClass dominantClass(float avgEmpty, float avgTransition, float avgPlank)
{
    if (avgPlank >= avgEmpty && avgPlank >= avgTransition) {
        return ModelClass::PlankHold;
    }
    if (avgTransition >= avgEmpty && avgTransition >= avgPlank) {
        return ModelClass::Transition;
    }
    return ModelClass::Empty;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    heatmapWidget = new Heatmap2DWidget(ui->heatmapHost);
    auto *heatmapLayout = new QVBoxLayout(ui->heatmapHost);
    heatmapLayout->setContentsMargins(0, 0, 0, 0);
    heatmapLayout->addWidget(heatmapWidget);

    serialManager = new SerialManager(this);
    frameParser = new FrameParser(this);
    preprocessor = new Preprocessor(this);
    localFramePlayer = new LocalFramePlayer(this);

    QVector<int> baseline(1600, 4095);
    preprocessor->setBaseline(baseline);
    preprocessor->setNormDiv(4095.0f);
    preprocessor->setNoiseThreshold(30.0f);
    preprocessor->setRawMinusBaseline(false);

    setChineseUiText();
    connectSignals();
    initializeModel();

    connect(ui->startStopButton, &QPushButton::clicked,
            this, &MainWindow::onStartStopClicked);
    connect(ui->saveButton, &QPushButton::clicked,
            this, &MainWindow::onSaveClicked);
    connect(ui->sourceComboBox, &QComboBox::currentIndexChanged,
            this, &MainWindow::onSourceChanged);
    connect(ui->loadFileButton, &QPushButton::clicked,
            this, &MainWindow::onLoadFileClicked);

    onSourceChanged(ui->sourceComboBox->currentIndex());
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::connectSignals()
{
    connect(serialManager, &SerialManager::framePayloadReady,
            frameParser, &FrameParser::processPayload);
    connect(localFramePlayer, &LocalFramePlayer::framePayloadReady,
            frameParser, &FrameParser::processPayload);
    connect(localFramePlayer, &LocalFramePlayer::playbackStatusChanged,
            this, &MainWindow::onPlaybackStatusChanged);
    connect(localFramePlayer, &LocalFramePlayer::playbackFinished,
            this, [this]() {
                isTesting = false;
                ui->startStopButton->setText(QString::fromUtf8(u8"\u5f00\u59cb\u6d4b\u8bd5"));
                ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u56de\u653e\u7ed3\u675f"));
            });

    connect(frameParser, &FrameParser::matrixFrameReady,
            preprocessor, &Preprocessor::processFrame);
    connect(preprocessor, &Preprocessor::preprocessedReady,
            this, &MainWindow::onPreprocessedReady);
    connect(serialManager, &SerialManager::connectionStatusChanged,
            this, &MainWindow::updateComPortDisplay);
}

void MainWindow::initializeModel()
{
    const QString modelPath = findModelPath();
    const bool loaded = plankModel.load(modelPath);

    ui->modelLabel->setText(loaded
        ? QString::fromUtf8(u8"ONNX Runtime: \u5df2\u63a5\u5165")
        : QString::fromUtf8(u8"ONNX Runtime: \u672a\u5c31\u7eea"));
    ui->modelDetailLabel->setText(loaded
        ? QString::fromUtf8(u8"\u6a21\u578b\u5df2\u52a0\u8f7d")
        : QString::fromUtf8(u8"\u6a21\u578b\u52a0\u8f7d\u5931\u8d25"));
    statusBar()->showMessage(plankModel.statusText(), 3000);
}

void MainWindow::setChineseUiText()
{
    ui->titleLabel->setText(QString::fromUtf8(u8"\u5e73\u677f\u652f\u6491\u8ba1\u65f6 Demo"));
    ui->panelTitleLabel->setText(QString::fromUtf8(u8"\u538b\u529b\u5206\u5e03\u70ed\u529b\u56fe"));
    ui->statsTitleLabel->setText(QString::fromUtf8(u8"\u5b9e\u65f6\u7edf\u8ba1"));
    ui->statusTitleLabel->setText(QString::fromUtf8(u8"\u8bbe\u5907\u4e0e\u6a21\u578b"));

    ui->sourceComboBox->clear();
    ui->sourceComboBox->addItem(QString::fromUtf8(u8"\u4e32\u53e3\u5b9e\u65f6"), QStringLiteral("serial"));
    ui->sourceComboBox->addItem(QString::fromUtf8(u8"\u672c\u5730\u6587\u4ef6"), QStringLiteral("file"));
    ui->sourceComboBox->setCurrentIndex(1);

    ui->comLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u7aef\u53e3: \u672a\u8fde\u63a5"));
    ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u5f85\u673a"));
    ui->timeLabel->setText(QStringLiteral("00:00.0"));
    ui->scoreLabel->setText(QString::fromUtf8(u8"\u7f6e\u4fe1\u5ea6: --"));
    ui->pressureLabel->setText(QString::fromUtf8(u8"\u538b\u529b\u603b\u548c: --"));
    ui->framesLabel->setText(QString::fromUtf8(u8"\u63a8\u7406\u5e27: 0"));
    ui->fileLabel->setText(QString::fromUtf8(u8"\u6587\u4ef6: \u672a\u9009\u62e9"));
    ui->startStopButton->setText(QString::fromUtf8(u8"\u5f00\u59cb\u6d4b\u8bd5"));
    ui->loadFileButton->setText(QString::fromUtf8(u8"\u9009\u62e9\u6587\u4ef6"));
    ui->saveButton->setText(QString::fromUtf8(u8"\u4fdd\u5b58\u8bb0\u5f55"));
}

void MainWindow::onPreprocessedReady(const PreprocessedFrame &frame)
{
    heatmapWidget->setFrame(frame.pressure1600, frame.rows, frame.cols);

    if (!isTesting) {
        ui->pressureLabel->setText(QString::fromUtf8(u8"\u538b\u529b\u603b\u548c: %1").arg(frame.pressureSum, 0, 'f', 1));
        return;
    }

    ++globalFrameIndex;

    std::vector<float> modelFrame(kPointCount, 0.0f);
    const int copyCount = std::min(kPointCount, int(frame.norm1600.size()));
    for (int i = 0; i < copyCount; ++i) {
        modelFrame[i] = frame.norm1600.at(i);
    }
    modelFrameBuffer.push_back(std::move(modelFrame));
    while (int(modelFrameBuffer.size()) > kSeqLen) {
        modelFrameBuffer.pop_front();
    }

    ui->pressureLabel->setText(QString::fromUtf8(u8"\u538b\u529b\u603b\u548c: %1").arg(frame.pressureSum, 0, 'f', 1));
    ui->framesLabel->setText(QString::fromUtf8(u8"\u63a8\u7406\u5e27: %1").arg(globalFrameIndex + 1));

    if (timerState == TimerState::InPlank && plankStartFrame >= 0) {
        const double liveSec = double(globalFrameIndex - plankStartFrame + 1) / double(kSampleRate);
        ui->timeLabel->setText(formatDuration(liveSec));
    }

    if (modelFrameBuffer.size() == kSeqLen && globalFrameIndex % kInferStride == kInferStride - 1) {
        processTimerInference();
    }
}

void MainWindow::updateComPortDisplay(const QString &portName)
{
    if (!isLocalFileSource()) {
        if (portName.trimmed().isEmpty()) {
            ui->comLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u7aef\u53e3: \u672a\u8fde\u63a5"));
        } else {
            ui->comLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u7aef\u53e3: %1").arg(portName));
        }
    }
}

void MainWindow::updateInferenceDisplay(const PlankInferenceResult &result, const PreprocessedFrame &frame)
{
    ui->pressureLabel->setText(QString::fromUtf8(u8"\u538b\u529b\u603b\u548c: %1").arg(frame.pressureSum, 0, 'f', 1));
    ui->framesLabel->setText(QString::fromUtf8(u8"\u63a8\u7406\u5e27: %1").arg(inferenceFrames));

    if (!result.ok) {
        ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u63a8\u7406\u5f02\u5e38"));
        ui->scoreLabel->setText(QString::fromUtf8(u8"\u7f6e\u4fe1\u5ea6: --"));
        ui->modelDetailLabel->setText(QString::fromUtf8(u8"\u63a8\u7406\u5f02\u5e38"));
        return;
    }

    lastScore = result.score;
    ui->actionLabel->setText(result.isPlank
        ? QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u5e73\u677f\u652f\u6491")
        : QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u975e\u5e73\u677f"));
    ui->scoreLabel->setText(QString::fromUtf8(u8"\u7f6e\u4fe1\u5ea6: %1%").arg(result.score * 100.0f, 0, 'f', 1));
}

void MainWindow::updatePlankDuration(bool isPlank, qint64 timestampMs)
{
    if (previousFrameTimestampMs > 0 && isPlank && previousFrameWasPlank) {
        const qint64 deltaMs = timestampMs - previousFrameTimestampMs;
        if (deltaMs > 0 && deltaMs < 2000) {
            plankSeconds += double(deltaMs) / 1000.0;
        }
    }

    previousFrameWasPlank = isPlank;
    previousFrameTimestampMs = timestampMs;
    ui->timeLabel->setText(formatDuration(plankSeconds));
}

void MainWindow::resetSession()
{
    plankModel.reset();
    previousFrameWasPlank = false;
    previousFrameTimestampMs = 0;
    plankSeconds = 0.0;
    inferenceFrames = 0;
    lastScore = 0.0f;
    globalFrameIndex = -1;
    plankStartFrame = -1;
    plankEndFrame = -1;
    confirmPlankCount = 0;
    hasEnteredPlank = false;
    timerState = TimerState::Idle;
    modelFrameBuffer.clear();
    ui->timeLabel->setText(QStringLiteral("00:00.0"));
    ui->scoreLabel->setText(QString::fromUtf8(u8"\u7f6e\u4fe1\u5ea6: --"));
    ui->framesLabel->setText(QString::fromUtf8(u8"\u63a8\u7406\u5e27: 0"));
    ui->modelDetailLabel->setText(QString::fromUtf8(u8"\u6709\u6548\u65f6\u957f: --"));
}

void MainWindow::processTimerInference()
{
    std::vector<float> input60;
    input60.reserve(kSeqLen * kPointCount);
    for (const std::vector<float> &frame : modelFrameBuffer) {
        input60.insert(input60.end(), frame.begin(), frame.end());
    }
    if (input60.size() != size_t(kSeqLen * kPointCount)) {
        return;
    }

    const PlankProbSequence probSeq = plankModel.inferClassProbs60(input60);
    if (!probSeq.ok
        || probSeq.empty.size() != kSeqLen
        || probSeq.transition.size() != kSeqLen
        || probSeq.plankHold.size() != kSeqLen) {
        ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u63a8\u7406\u5f02\u5e38"));
        return;
    }

    ++inferenceFrames;
    const std::vector<float> &probs60 = probSeq.plankHold;
    const float avgEmpty = meanRecentFrames(probSeq.empty);
    const float avgTransition = meanRecentFrames(probSeq.transition);
    const float avgPlank = meanRecentFrames(probSeq.plankHold);
    const ModelClass currentClass = dominantClass(avgEmpty, avgTransition, avgPlank);

    lastScore = avgPlank;
    ui->scoreLabel->setText(QString::fromUtf8(u8"\u7f6e\u4fe1\u5ea6: %1%").arg(lastScore * 100.0f, 0, 'f', 1));

    const qint64 windowStartFrame = globalFrameIndex - (kSeqLen - 1);
    const int localStartIndex = findPlankStartInWindow(probs60);
    const int localEndIndex = findPlankEndInWindow(probs60);
    const bool windowTailHigh = localEndIndex >= kSeqLen - 1;

    if (!hasEnteredPlank) {
        if (currentClass == ModelClass::PlankHold && windowTailHigh && localStartIndex >= 0) {
            ++confirmPlankCount;
            if (confirmPlankCount >= kConfirmInferCount) {
                plankStartFrame = windowStartFrame + localStartIndex;
                plankEndFrame = -1;
                hasEnteredPlank = true;
                setTimerState(TimerState::InPlank);
            } else {
                setTimerState(TimerState::Preparing);
            }
        } else {
            confirmPlankCount = 0;
            setTimerState(currentClass == ModelClass::Transition
                              ? TimerState::Preparing
                              : TimerState::Idle);
        }
        return;
    }

    if (currentClass == ModelClass::PlankHold && windowTailHigh && localEndIndex >= 0) {
        confirmPlankCount = kConfirmInferCount;
        plankEndFrame = windowStartFrame + localEndIndex;
        setTimerState(TimerState::InPlank);
        return;
    }

    if (currentClass == ModelClass::Transition) {
        if (localEndIndex >= 0) {
            plankEndFrame = windowStartFrame + localEndIndex;
        }
        if (plankStartFrame >= 0 && plankEndFrame >= plankStartFrame) {
            const double durationSec = double(plankEndFrame - plankStartFrame + 1) / double(kSampleRate);
            ui->timeLabel->setText(formatDuration(durationSec));
        }
        setTimerState(TimerState::Finishing);
        return;
    }

    if (localEndIndex >= 0) {
        plankEndFrame = windowStartFrame + localEndIndex;
    } else if (plankEndFrame < 0) {
        plankEndFrame = globalFrameIndex;
    }

    const double durationSec = double(plankEndFrame - plankStartFrame + 1) / double(kSampleRate);
    plankSeconds = std::max(0.0, durationSec);
    ui->timeLabel->setText(formatDuration(plankSeconds));
    ui->modelDetailLabel->setText(QString::fromUtf8(u8"\u6700\u7ec8\u6709\u6548\u65f6\u957f: %1")
                                      .arg(formatDuration(plankSeconds)));

    if (durationSec >= kMinPlankSec) {
        setTimerState(TimerState::Finished);
    } else {
        confirmPlankCount = 0;
        hasEnteredPlank = false;
        plankStartFrame = -1;
        plankEndFrame = -1;
        plankSeconds = 0.0;
        setTimerState(TimerState::Idle);
    }
}

bool MainWindow::isLocalFileSource() const
{
    return ui->sourceComboBox->currentData().toString() == QStringLiteral("file");
}

void MainWindow::setTimerState(TimerState state)
{
    timerState = state;
    switch (timerState) {
    case TimerState::Idle:
        ui->actionLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u72b6\u6001: \u7a7a\u7f6e"));
        break;
    case TimerState::Preparing:
        ui->actionLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u72b6\u6001: \u51c6\u5907/\u8c03\u6574\u4e2d"));
        break;
    case TimerState::InPlank:
        ui->actionLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u72b6\u6001: \u5e73\u677f\u8ba1\u65f6\u4e2d"));
        break;
    case TimerState::Finishing:
        ui->actionLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u72b6\u6001: \u7ed3\u675f/\u79bb\u5f00\u4e2d"));
        break;
    case TimerState::Finished:
        ui->actionLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u72b6\u6001: \u5df2\u7ed3\u675f"));
        break;
    }
}

QString MainWindow::formatDuration(double seconds) const
{
    const int totalTenths = int(seconds * 10.0 + 0.5);
    const int minutes = totalTenths / 600;
    const int secs = (totalTenths / 10) % 60;
    const int tenths = totalTenths % 10;
    return QStringLiteral("%1:%2.%3")
        .arg(minutes, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'))
        .arg(tenths);
}

void MainWindow::onStartStopClicked()
{
    if (!isTesting) {
        resetSession();
        isTesting = true;
        ui->startStopButton->setText(QString::fromUtf8(u8"\u505c\u6b62\u6d4b\u8bd5"));
        ui->actionLabel->setText(isLocalFileSource()
            ? QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u672c\u5730\u56de\u653e\u4e2d")
            : QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u91c7\u96c6\u4e2d"));

        if (isLocalFileSource()) {
            localFramePlayer->start();
        }

        statusBar()->showMessage(QString::fromUtf8(u8"\u6d4b\u8bd5\u5df2\u5f00\u59cb"), 2000);
        return;
    }

    isTesting = false;
    previousFrameWasPlank = false;
    previousFrameTimestampMs = 0;
    if (isLocalFileSource()) {
        localFramePlayer->stop();
    }

    ui->startStopButton->setText(QString::fromUtf8(u8"\u5f00\u59cb\u6d4b\u8bd5"));
    ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u5df2\u505c\u6b62"));
    statusBar()->showMessage(QString::fromUtf8(u8"\u6d4b\u8bd5\u5df2\u505c\u6b62"), 2000);
}

void MainWindow::onSaveClicked()
{
    const QString fileName = QFileDialog::getSaveFileName(
        this,
        QString::fromUtf8(u8"\u4fdd\u5b58\u8bb0\u5f55"),
        QStringLiteral("plank_record.txt"),
        QStringLiteral("Text Files (*.txt);;All Files (*.*)"));

    if (fileName.isEmpty()) {
        return;
    }

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        statusBar()->showMessage(QString::fromUtf8(u8"\u8bb0\u5f55\u4fdd\u5b58\u5931\u8d25"), 2000);
        return;
    }

    QTextStream out(&file);
    out << "Plank Timer Record\n";
    out << "Duration: " << formatDuration(plankSeconds) << "\n";
    out << "Frames: " << inferenceFrames << "\n";
    out << "Last score: " << QString::number(lastScore, 'f', 4) << "\n";
    out << "Model: " << plankModel.statusText() << "\n";
    out << "Source: " << (isLocalFileSource() ? "file" : "serial") << "\n";
    out << "File: " << localFramePlayer->filePath() << "\n";

    statusBar()->showMessage(QString::fromUtf8(u8"\u8bb0\u5f55\u5df2\u4fdd\u5b58"), 2000);
}

void MainWindow::onSourceChanged(int index)
{
    Q_UNUSED(index);

    isTesting = false;
    localFramePlayer->stop();
    resetSession();

    const bool fileSource = isLocalFileSource();
    ui->loadFileButton->setEnabled(fileSource);
    ui->fileLabel->setVisible(fileSource);

    if (fileSource) {
        serialManager->stopMonitoring();
        ui->comLabel->setText(QString::fromUtf8(u8"\u6570\u636e\u6e90: \u672c\u5730\u6587\u4ef6"));
        ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u7b49\u5f85\u6587\u4ef6"));
    } else {
        serialManager->startMonitoring();
        ui->fileLabel->setText(QString::fromUtf8(u8"\u6587\u4ef6: \u672a\u9009\u62e9"));
        ui->comLabel->setText(QString::fromUtf8(u8"\u5f53\u524d\u7aef\u53e3: \u672a\u8fde\u63a5"));
        ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u5f85\u673a"));
    }

    ui->startStopButton->setText(QString::fromUtf8(u8"\u5f00\u59cb\u6d4b\u8bd5"));
}

void MainWindow::onLoadFileClicked()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        QString::fromUtf8(u8"\u9009\u62e9\u538b\u529b\u5e27\u65e5\u5fd7"),
        QString(),
        QStringLiteral("Text Files (*.txt *.log);;All Files (*.*)"));

    if (fileName.isEmpty()) {
        return;
    }

    QString errorMessage;
    if (!localFramePlayer->loadFile(fileName, &errorMessage)) {
        ui->fileLabel->setText(QString::fromUtf8(u8"\u6587\u4ef6: \u52a0\u8f7d\u5931\u8d25"));
        statusBar()->showMessage(errorMessage, 4000);
        return;
    }

    const QFileInfo fileInfo(fileName);
    ui->fileLabel->setText(QString::fromUtf8(u8"\u6587\u4ef6: %1 (%2 \u5e27)")
                               .arg(fileInfo.fileName())
                               .arg(localFramePlayer->frameCount()));
    ui->actionLabel->setText(QString::fromUtf8(u8"\u52a8\u4f5c\u72b6\u6001: \u6587\u4ef6\u5df2\u5c31\u7eea"));
}

void MainWindow::onPlaybackStatusChanged(const QString &message)
{
    statusBar()->showMessage(message, 2000);
}
