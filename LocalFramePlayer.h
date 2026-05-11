#ifndef LOCALFRAMEPLAYER_H
#define LOCALFRAMEPLAYER_H

#include <QObject>
#include <QByteArray>
#include <QTimer>
#include <QVector>

class LocalFramePlayer : public QObject
{
    Q_OBJECT

public:
    explicit LocalFramePlayer(QObject *parent = nullptr);

    bool loadFile(const QString &filePath, QString *errorMessage = nullptr);
    void start();
    void stop();
    void reset();

    bool hasFrames() const;
    int frameCount() const;
    int currentIndex() const;
    QString filePath() const;

signals:
    void framePayloadReady(const QByteArray &payload3200);
    void playbackStatusChanged(const QString &message);
    void playbackFinished();

private slots:
    void emitNextFrame();

private:
    static bool parseLogLine(const QString &line, QByteArray *payload3200);
    static bool parseHexBytes(const QString &hexText, QByteArray *bytes);

    QVector<QByteArray> m_payloads;
    QTimer m_timer;
    QString m_filePath;
    int m_index = 0;
};

#endif // LOCALFRAMEPLAYER_H
