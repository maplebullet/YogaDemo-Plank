#include "Preprocessor.h"

#include <QDebug>
#include <algorithm>

Preprocessor::Preprocessor(QObject *parent)
    : QObject(parent)
{
}

void Preprocessor::setBaseline(const QVector<int> &baseline1600)
{
    m_baseline1600 = baseline1600;
}

void Preprocessor::setNormDiv(float value)
{
    if (value > 1e-6f) {
        m_normDiv = value;
    }
}

void Preprocessor::setNoiseThreshold(float value)
{
    m_noiseThreshold = qMax(0.0f, value);
}

void Preprocessor::setRawMinusBaseline(bool enabled)
{
    m_rawMinusBaseline = enabled;
}

void Preprocessor::processFrame(const FrameMatrix &frame)
{
    const int pointCount = frame.rows * frame.cols;

    if (frame.values1600.size() != pointCount) {
        emit errorOccurred(QStringLiteral("Preprocessor: input size mismatch"));
        return;
    }

    if (!m_baseline1600.isEmpty() && m_baseline1600.size() != pointCount) {
        emit errorOccurred(QStringLiteral("Preprocessor: baseline size mismatch"));
        return;
    }

    PreprocessedFrame out;
    out.rows = frame.rows;
    out.cols = frame.cols;
    out.timestampMs = frame.timestampMs;
    out.source = frame.source;

    out.pressure1600.resize(pointCount);
    out.norm1600.resize(pointCount);

    float sum = 0.0f;
    for (int i = 0; i < pointCount; ++i) {
        const float raw = static_cast<float>(frame.values1600[i]);

        float displayPressure = 0.0f;
        float modelPressure = 0.0f;
        if (raw > 0.0f && raw <= 4095.0f) {
            displayPressure = (-0.02442f * raw + 100.0f) * 7.5f;

            const float baseline = (m_baseline1600.size() == pointCount)
                                       ? static_cast<float>(m_baseline1600[i])
                                       : 0.0f;
            const float pressureDiff = m_rawMinusBaseline ? (raw - baseline)
                                                          : (baseline - raw);
            modelPressure = std::max(0.0f, pressureDiff - m_noiseThreshold);
        }

        displayPressure = qBound(0.0f, displayPressure, m_maxPressure);

        const float norm = std::min(modelPressure / m_normDiv, 1.5f);
        out.pressure1600[i] = displayPressure;
        out.norm1600[i] = norm;
        sum += displayPressure;
    }

    out.pressureSum = sum;
    emit preprocessedReady(out);
}
