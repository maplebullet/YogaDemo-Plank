#pragma once

#include <QString>
#include <QVector>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <onnxruntime_cxx_api.h>

struct PlankInferenceResult
{
    bool ok = false;
    bool isPlank = false;
    float score = 0.0f;
    QString message;
};

struct PlankProbSequence
{
    bool ok = false;
    std::vector<float> empty;
    std::vector<float> transition;
    std::vector<float> plankHold;
};

class PlankTimerModel
{
public:
    PlankTimerModel();

    bool load(const QString &modelPath);
    bool isLoaded() const;
    QString statusText() const;
    QString inputDescription() const;
    int windowFrames() const;

    void reset();
    PlankInferenceResult infer(const QVector<float> &norm1600);
    std::vector<float> inferPlankProbs60(const std::vector<float> &input60);
    PlankProbSequence inferClassProbs60(const std::vector<float> &input60);

private:
    PlankProbSequence runClassProbSequence(const std::vector<float> &inputData);
    void inspectModel();
    void configureInputBuffer();
    static QString shapeToText(const std::vector<int64_t> &shape);

    Ort::Env m_env;
    Ort::SessionOptions m_sessionOptions;
    std::unique_ptr<Ort::Session> m_session;
    Ort::AllocatorWithDefaultOptions m_allocator;

    std::string m_inputName;
    std::string m_outputName;
    std::vector<int64_t> m_inputShape;
    std::vector<int64_t> m_runtimeInputShape;
    std::vector<int64_t> m_outputShape;

    std::deque<std::vector<float>> m_history;
    int m_windowFrames = 1;
    size_t m_inputElementCount = 1600;
    size_t m_classCount = 0;
    QString m_statusText = QStringLiteral("model not loaded");
};
