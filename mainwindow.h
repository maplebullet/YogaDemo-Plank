#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QElapsedTimer>
#include <QMainWindow>
#include <deque>
#include <vector>

#include "FrameParser.h"
#include "LocalFramePlayer.h"
#include "PlankTimerModel.h"
#include "Preprocessor.h"
#include "serialmanager.h"

class Heatmap2DWidget;

enum class TimerState {
    Idle,
    Preparing,
    InPlank,
    Finishing,
    Finished
};

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onPreprocessedReady(const PreprocessedFrame &frame);
    void updateComPortDisplay(const QString &portName);
    void onStartStopClicked();
    void onSaveClicked();
    void onSourceChanged(int index);
    void onLoadFileClicked();
    void onPlaybackStatusChanged(const QString &message);

private:
    void connectSignals();
    void initializeModel();
    void updateInferenceDisplay(const PlankInferenceResult &result, const PreprocessedFrame &frame);
    void updatePlankDuration(bool isPlank, qint64 timestampMs);
    void processTimerInference();
    void resetSession();
    bool isLocalFileSource() const;
    void setChineseUiText();
    void setTimerState(TimerState state);
    QString formatDuration(double seconds) const;

    Ui::MainWindow *ui = nullptr;

    SerialManager *serialManager = nullptr;
    FrameParser *frameParser = nullptr;
    Preprocessor *preprocessor = nullptr;
    Heatmap2DWidget *heatmapWidget = nullptr;
    LocalFramePlayer *localFramePlayer = nullptr;

    PlankTimerModel plankModel;

    bool isTesting = false;
    bool previousFrameWasPlank = false;
    qint64 previousFrameTimestampMs = 0;
    double plankSeconds = 0.0;
    int inferenceFrames = 0;
    float lastScore = 0.0f;

    TimerState timerState = TimerState::Idle;
    qint64 globalFrameIndex = -1;
    qint64 plankStartFrame = -1;
    qint64 plankEndFrame = -1;
    int confirmPlankCount = 0;
    bool hasEnteredPlank = false;
    std::deque<std::vector<float>> modelFrameBuffer;
};

#endif // MAINWINDOW_H
