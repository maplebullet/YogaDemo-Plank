#include "PlankTimerModel.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kPointCount = 1600;
constexpr int kDefaultDynamicWindow = 60;
constexpr size_t kEmptyClassIndex = 0;
constexpr size_t kTransitionClassIndex = 1;
constexpr size_t kPlankHoldClassIndex = 2;
constexpr float kPlankHoldThreshold = 0.5f;

std::wstring toOrtPath(const QString &path)
{
    return QDir::toNativeSeparators(path).toStdWString();
}

std::vector<float> softmax(const float *data, size_t count)
{
    std::vector<float> probs(count, 0.0f);
    if (count == 0) {
        return probs;
    }

    float maxValue = data[0];
    for (size_t i = 1; i < count; ++i) {
        maxValue = std::max(maxValue, data[i]);
    }

    float sum = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        probs[i] = std::exp(data[i] - maxValue);
        sum += probs[i];
    }

    if (sum > 1e-6f) {
        for (float &p : probs) {
            p /= sum;
        }
    }
    return probs;
}
}

PlankTimerModel::PlankTimerModel()
    : m_env(ORT_LOGGING_LEVEL_WARNING, "YogaDemo-Plank")
{
    m_sessionOptions.SetIntraOpNumThreads(1);
    m_sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
}

bool PlankTimerModel::load(const QString &modelPath)
{
    reset();

    QFileInfo modelInfo(modelPath);
    if (!modelInfo.exists()) {
        m_statusText = QStringLiteral("model file not found: %1").arg(modelPath);
        return false;
    }

    try {
        const std::wstring nativePath = toOrtPath(modelInfo.absoluteFilePath());
        m_session = std::make_unique<Ort::Session>(m_env, nativePath.c_str(), m_sessionOptions);
        inspectModel();
        configureInputBuffer();
        m_statusText = QStringLiteral("model loaded: %1").arg(modelInfo.fileName());
        return true;
    } catch (const Ort::Exception &e) {
        m_session.reset();
        m_statusText = QStringLiteral("ONNX Runtime load failed: %1").arg(QString::fromUtf8(e.what()));
        qWarning() << m_statusText;
        return false;
    }
}

bool PlankTimerModel::isLoaded() const
{
    return m_session != nullptr;
}

QString PlankTimerModel::statusText() const
{
    return m_statusText;
}

QString PlankTimerModel::inputDescription() const
{
    if (m_inputName.empty()) {
        return QStringLiteral("input: unknown");
    }

    return QStringLiteral("input %1 %2, window %3 frames")
        .arg(QString::fromStdString(m_inputName),
             shapeToText(m_runtimeInputShape))
        .arg(m_windowFrames);
}

int PlankTimerModel::windowFrames() const
{
    return m_windowFrames;
}

void PlankTimerModel::reset()
{
    m_history.clear();
}

std::vector<float> PlankTimerModel::inferPlankProbs60(const std::vector<float> &input60)
{
    if (!m_session || input60.size() != size_t(kDefaultDynamicWindow * kPointCount)) {
        return {};
    }

    return inferClassProbs60(input60).plankHold;
}

PlankProbSequence PlankTimerModel::inferClassProbs60(const std::vector<float> &input60)
{
    if (!m_session || input60.size() != size_t(kDefaultDynamicWindow * kPointCount)) {
        return {};
    }

    return runClassProbSequence(input60);
}

PlankInferenceResult PlankTimerModel::infer(const QVector<float> &norm1600)
{
    PlankInferenceResult result;
    if (!m_session) {
        result.message = m_statusText;
        return result;
    }
    if (norm1600.size() != kPointCount) {
        result.message = QStringLiteral("input frame is not 40x40");
        return result;
    }

    std::vector<float> frame(kPointCount);
    for (int i = 0; i < kPointCount; ++i) {
        frame[i] = qBound(0.0f, norm1600.at(i), 1.0f);
    }

    m_history.push_back(std::move(frame));
    while (int(m_history.size()) > m_windowFrames) {
        m_history.pop_front();
    }

    std::vector<float> inputData(m_inputElementCount, 0.0f);
    const int availableFrames = int(m_history.size());
    const int framesToCopy = std::min(availableFrames, m_windowFrames);
    const size_t startFrame = size_t(m_windowFrames - framesToCopy);

    for (int i = 0; i < framesToCopy; ++i) {
        const std::vector<float> &src = m_history.at(availableFrames - framesToCopy + i);
        const size_t dstOffset = (startFrame + size_t(i)) * kPointCount;
        std::copy(src.begin(), src.end(), inputData.begin() + dstOffset);
    }

    try {
        const PlankProbSequence probs60 = runClassProbSequence(inputData);
        if (!probs60.ok || probs60.plankHold.empty()) {
            result.message = QStringLiteral("empty model output");
            return result;
        }

        result.ok = true;
        result.score = probs60.plankHold.back();
        result.isPlank = result.score >= kPlankHoldThreshold;
        return result;
    } catch (const Ort::Exception &e) {
        result.message = QStringLiteral("inference failed: %1").arg(QString::fromUtf8(e.what()));
        return result;
    }
}

PlankProbSequence PlankTimerModel::runClassProbSequence(const std::vector<float> &inputData)
{
    PlankProbSequence result;
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
        memoryInfo,
        const_cast<float *>(inputData.data()),
        inputData.size(),
        m_runtimeInputShape.data(),
        m_runtimeInputShape.size());

    const char *inputNames[] = {m_inputName.c_str()};
    const char *outputNames[] = {m_outputName.c_str()};
    auto outputs = m_session->Run(Ort::RunOptions{nullptr},
                                  inputNames,
                                  &inputTensor,
                                  1,
                                  outputNames,
                                  1);

    if (outputs.empty() || !outputs[0].IsTensor()) {
        return result;
    }

    auto outputInfo = outputs[0].GetTensorTypeAndShapeInfo();
    const size_t outputCount = outputInfo.GetElementCount();
    const float *outputData = outputs[0].GetTensorData<float>();
    if (outputCount == 0 || outputData == nullptr) {
        return result;
    }

    size_t classCount = m_classCount;
    if (classCount == 0 || outputCount % classCount != 0) {
        classCount = 3;
    }
    if (classCount <= kPlankHoldClassIndex || outputCount % classCount != 0) {
        return result;
    }

    const size_t frameCount = outputCount / classCount;
    result.empty.assign(frameCount, 0.0f);
    result.transition.assign(frameCount, 0.0f);
    result.plankHold.assign(frameCount, 0.0f);
    for (size_t t = 0; t < frameCount; ++t) {
        const float *logits = outputData + t * classCount;
        const std::vector<float> probs = softmax(logits, classCount);
        result.empty[t] = probs[kEmptyClassIndex];
        result.transition[t] = probs[kTransitionClassIndex];
        result.plankHold[t] = probs[kPlankHoldClassIndex];
    }

    result.ok = true;
    return result;
}

void PlankTimerModel::inspectModel()
{
    Ort::AllocatedStringPtr inputName = m_session->GetInputNameAllocated(0, m_allocator);
    Ort::AllocatedStringPtr outputName = m_session->GetOutputNameAllocated(0, m_allocator);
    m_inputName = inputName.get();
    m_outputName = outputName.get();

    Ort::TypeInfo inputTypeInfo = m_session->GetInputTypeInfo(0);
    auto tensorInfo = inputTypeInfo.GetTensorTypeAndShapeInfo();
    m_inputShape = tensorInfo.GetShape();

    Ort::TypeInfo outputTypeInfo = m_session->GetOutputTypeInfo(0);
    auto outputTensorInfo = outputTypeInfo.GetTensorTypeAndShapeInfo();
    m_outputShape = outputTensorInfo.GetShape();
    if (!m_outputShape.empty() && m_outputShape.back() > 0) {
        m_classCount = size_t(m_outputShape.back());
    }

    qDebug() << "[PlankTimerModel] input"
             << QString::fromStdString(m_inputName)
             << shapeToText(m_inputShape);
    qDebug() << "[PlankTimerModel] output"
             << QString::fromStdString(m_outputName)
             << shapeToText(m_outputShape);
}

void PlankTimerModel::configureInputBuffer()
{
    m_runtimeInputShape = m_inputShape;

    size_t knownProduct = 1;
    QVector<int> dynamicIndexes;
    for (int i = 0; i < int(m_runtimeInputShape.size()); ++i) {
        const int64_t dim = m_runtimeInputShape.at(i);
        if (dim > 0) {
            knownProduct *= size_t(dim);
        } else {
            dynamicIndexes.push_back(i);
        }
    }

    if (dynamicIndexes.isEmpty()) {
        m_inputElementCount = knownProduct;
    } else {
        for (int index : dynamicIndexes) {
            if (index == 0) {
                m_runtimeInputShape[index] = 1;
            } else {
                m_runtimeInputShape[index] = kDefaultDynamicWindow;
            }
        }

        m_inputElementCount = 1;
        for (int64_t dim : m_runtimeInputShape) {
            m_inputElementCount *= size_t(dim);
        }
    }

    if (m_inputElementCount % kPointCount != 0) {
        throw Ort::Exception("model input element count is not a multiple of 1600", ORT_INVALID_ARGUMENT);
    }

    m_windowFrames = std::max(1, int(m_inputElementCount / kPointCount));
    qDebug() << "[PlankTimerModel] runtime input"
             << shapeToText(m_runtimeInputShape)
             << "windowFrames =" << m_windowFrames;
}

QString PlankTimerModel::shapeToText(const std::vector<int64_t> &shape)
{
    QStringList parts;
    for (int64_t dim : shape) {
        parts << (dim > 0 ? QString::number(dim) : QStringLiteral("?"));
    }
    return QStringLiteral("[%1]").arg(parts.join(QStringLiteral(", ")));
}
