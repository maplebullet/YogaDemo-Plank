#include "LocalFramePlayer.h"

#include "SerialConfig.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

namespace {
constexpr int kSampleRate = 20;
constexpr int kFrameIntervalMs = 1000 / kSampleRate;
}

LocalFramePlayer::LocalFramePlayer(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(kFrameIntervalMs);
    connect(&m_timer, &QTimer::timeout,
            this, &LocalFramePlayer::emitNextFrame);
}

bool LocalFramePlayer::loadFile(const QString &filePath, QString *errorMessage)
{
    stop();
    reset();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("open file failed: %1").arg(file.errorString());
        }
        return false;
    }

    QVector<QByteArray> parsedPayloads;
    QTextStream stream(&file);
    int lineNumber = 0;
    while (!stream.atEnd()) {
        ++lineNumber;
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty()) {
            continue;
        }

        QByteArray payload;
        if (parseLogLine(line, &payload)) {
            parsedPayloads.push_back(payload);
        }
    }

    if (parsedPayloads.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("no valid 3200-byte payload found");
        }
        return false;
    }

    m_payloads = std::move(parsedPayloads);
    m_filePath = QFileInfo(filePath).absoluteFilePath();
    m_index = 0;
    emit playbackStatusChanged(QStringLiteral("file loaded: %1 frames").arg(m_payloads.size()));
    return true;
}

void LocalFramePlayer::start()
{
    if (m_payloads.isEmpty()) {
        emit playbackStatusChanged(QStringLiteral("no local file loaded"));
        return;
    }

    if (m_index >= m_payloads.size()) {
        m_index = 0;
    }

    m_timer.start();
    emit playbackStatusChanged(QStringLiteral("local playback started"));
}

void LocalFramePlayer::stop()
{
    if (m_timer.isActive()) {
        m_timer.stop();
        emit playbackStatusChanged(QStringLiteral("local playback stopped"));
    }
}

void LocalFramePlayer::reset()
{
    m_index = 0;
}

bool LocalFramePlayer::hasFrames() const
{
    return !m_payloads.isEmpty();
}

int LocalFramePlayer::frameCount() const
{
    return m_payloads.size();
}

int LocalFramePlayer::currentIndex() const
{
    return m_index;
}

QString LocalFramePlayer::filePath() const
{
    return m_filePath;
}

void LocalFramePlayer::emitNextFrame()
{
    if (m_index >= m_payloads.size()) {
        m_timer.stop();
        emit playbackFinished();
        emit playbackStatusChanged(QStringLiteral("local playback finished"));
        return;
    }

    emit framePayloadReady(m_payloads.at(m_index));
    ++m_index;
}

bool LocalFramePlayer::parseLogLine(const QString &line, QByteArray *payload3200)
{
    int hexStart = line.indexOf(QLatin1Char(']'));
    if (hexStart < 0) {
        hexStart = line.indexOf(QLatin1Char(':'));
    }
    if (hexStart < 0 || hexStart + 1 >= line.size()) {
        return false;
    }

    QByteArray bytes;
    if (!parseHexBytes(line.mid(hexStart + 1), &bytes)) {
        return false;
    }

    if (bytes.size() == FRAME_TOTAL_LEN && bytes.startsWith(FRAME_HEADER)) {
        *payload3200 = bytes.mid(FRAME_HEADER_LEN, FRAME_VALID_DATA_LEN);
        return payload3200->size() == FRAME_VALID_DATA_LEN;
    }

    if (bytes.size() == FRAME_VALID_DATA_LEN) {
        *payload3200 = bytes;
        return true;
    }

    return false;
}

bool LocalFramePlayer::parseHexBytes(const QString &hexText, QByteArray *bytes)
{
    bytes->clear();

    static const QRegularExpression hexBytePattern(QStringLiteral("\\b[0-9A-Fa-f]{2}\\b"));
    QRegularExpressionMatchIterator it = hexBytePattern.globalMatch(hexText);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        bool ok = false;
        const int value = match.capturedView(0).toInt(&ok, 16);
        if (!ok) {
            return false;
        }
        bytes->append(char(value));
    }

    return !bytes->isEmpty();
}
