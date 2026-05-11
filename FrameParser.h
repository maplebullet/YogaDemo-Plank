#ifndef FRAMEPARSER_H
#define FRAMEPARSER_H

#include <QObject>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

struct FrameMatrix
{
    QVector<int> values1600;
    int rows = 40;
    int cols = 40;
    qint64 timestampMs = 0;
    QString source;
};

class FrameParser : public QObject
{
    Q_OBJECT

public:
    explicit FrameParser(QObject *parent = nullptr);

    void setMatrixShape(int rows, int cols);

public slots:
    void processPayload(const QByteArray &payload3200);

signals:
    void values1600Ready(const QVector<int> &values1600);
    void matrixFrameReady(const FrameMatrix &frame);
    void errorOccurred(const QString &msg);

private:
    bool parsePayload3200(const QByteArray &payload3200, QVector<int> &values1600) const;

    int m_rows = 40;
    int m_cols = 40;
};

#endif // FRAMEPARSER_H
