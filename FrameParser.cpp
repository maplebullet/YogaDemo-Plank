#include "FrameParser.h"

FrameParser::FrameParser(QObject *parent)
    : QObject(parent)
{
}

void FrameParser::setMatrixShape(int rows, int cols)
{
    if (rows > 0 && cols > 0) {
        m_rows = rows;
        m_cols = cols;
    }
}

bool FrameParser::parsePayload3200(const QByteArray &payload3200, QVector<int> &values1600) const
{
    const int pointCount = m_rows * m_cols;
    const int expectedBytes = pointCount * 2;
    if (payload3200.size() != expectedBytes) {
        return false;
    }

    values1600.clear();
    values1600.reserve(pointCount);
    for (int i = 0; i < expectedBytes; i += 2) {
        const quint16 value = (static_cast<quint8>(payload3200[i + 1]) << 8)
                              | static_cast<quint8>(payload3200[i]);
        values1600.push_back(static_cast<int>(value));
    }

    return values1600.size() == pointCount;
}

void FrameParser::processPayload(const QByteArray &payload3200)
{
    QVector<int> values1600;
    if (!parsePayload3200(payload3200, values1600)) {
        emit errorOccurred(QStringLiteral("FrameParser: invalid payload size"));
        return;
    }

    emit values1600Ready(values1600);

    FrameMatrix frame;
    frame.values1600 = values1600;
    frame.rows = m_rows;
    frame.cols = m_cols;
    frame.timestampMs = QDateTime::currentMSecsSinceEpoch();
    frame.source = QStringLiteral("serial payload");
    emit matrixFrameReady(frame);
}
