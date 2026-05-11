#ifndef PREPROCESSOR_H
#define PREPROCESSOR_H

#include <QObject>
#include <QVector>
#include <QString>

#include "FrameParser.h"

struct PreprocessedFrame
{
    QVector<float> pressure1600;
    QVector<float> norm1600;
    int rows = 40;
    int cols = 40;
    float pressureSum = 0.0f;
    qint64 timestampMs = 0;
    QString source;
};

class Preprocessor : public QObject
{
    Q_OBJECT

public:
    explicit Preprocessor(QObject *parent = nullptr);

    void setBaseline(const QVector<int> &baseline1600);
    void setNormDiv(float value);
    void setNoiseThreshold(float value);
    void setRawMinusBaseline(bool enabled);

public slots:
    void processFrame(const FrameMatrix &frame);

signals:
    void preprocessedReady(const PreprocessedFrame &frame);
    void errorOccurred(const QString &msg);

private:
    QVector<int> m_baseline1600;
    float m_normDiv = 99.0f;
    float m_noiseThreshold = 0.0f;
    float m_maxPressure = 100.0f;
    bool m_rawMinusBaseline = true;
};

#endif // PREPROCESSOR_H
