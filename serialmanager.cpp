#include "serialmanager.h"

#include <QDateTime>
#include <QFile>
#include <QMetaObject>
#include <QMutexLocker>
#include <QTextStream>

SerialManager::SerialManager(QObject *parent)
    : QObject(parent)
{
    m_serial = new QSerialPort(this);
    connect(m_serial, &QSerialPort::errorOccurred,
            this, &SerialManager::handleSerialError);

    m_readTimer = new QTimer(this);
    m_readTimer->setInterval(READ_TIMER_INTERVAL);
    connect(m_readTimer, &QTimer::timeout,
            this, &SerialManager::checkDataTimeout);

    m_workerThread = new QThread(this);
    m_serialWorker = new SerialWorker();
    m_serialWorker->moveToThread(m_workerThread);
    m_workerThread->start();

    connect(m_serialWorker, &SerialWorker::portFound,
            this, &SerialManager::obtainedSerialPortInformation);
    connect(m_serialWorker, &SerialWorker::scanTimeout,
            this, &SerialManager::onScanTimeout);
    connect(m_serialWorker, &SerialWorker::workConnectionError,
            this, &SerialManager::onWorkerError);
    connect(this, &SerialManager::signalDestroyWorker,
            m_serialWorker, &SerialWorker::deleteLater,
            Qt::QueuedConnection);
}

SerialManager::~SerialManager()
{
    if (m_readTimer) {
        m_readTimer->stop();
    }

    if (m_serial && m_serial->isOpen()) {
        m_serial->close();
    }

    if (m_workerThread && m_workerThread->isRunning()) {
        emit signalDestroyWorker();
        m_workerThread->quit();
        if (!m_workerThread->wait(5000)) {
            m_workerThread->terminate();
            m_workerThread->wait(1000);
        }
    }
}

void SerialManager::setSaveRawEnabled(bool enabled)
{
    m_saveRawEnabled = enabled;
}

void SerialManager::setRawSaveFilePath(const QString &filePath)
{
    m_rawSaveFilePath = filePath;
}

void SerialManager::startMonitoring()
{
    QMetaObject::invokeMethod(m_serialWorker, "startScanning", Qt::QueuedConnection);
}

void SerialManager::stopMonitoring()
{
    if (m_readTimer) {
        m_readTimer->stop();
    }

    {
        QMutexLocker locker(&m_bufferMutex);
        m_buffer.clear();
    }

    {
        QMutexLocker locker(&m_serialMutex);
        if (m_serial && m_serial->isOpen()) {
            m_serial->close();
        }
    }

    QMetaObject::invokeMethod(m_serialWorker, "stopProcessing", Qt::QueuedConnection);
    emit connectionStatusChanged(QStringLiteral(""));
}

void SerialManager::obtainedSerialPortInformation(const QString &portName)
{
    QMutexLocker locker(&m_serialMutex);

    if (m_serial->isOpen()) {
        m_serial->close();
    }

    m_serial->setPortName(portName);
    m_serial->setBaudRate(BAUD_RATE);
    m_serial->setDataBits(DATA_BITS);
    m_serial->setParity(PARITY);
    m_serial->setStopBits(STOP_BITS);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (m_serial->open(QIODevice::ReadWrite)) {
        connect(m_serial, &QSerialPort::readyRead,
                this, &SerialManager::handleReadyRead,
                Qt::UniqueConnection);

        m_readTimer->start();
        m_invalidFrameCount = 0;
        m_packetLossCount = 0;
        m_lastDataMs = QDateTime::currentMSecsSinceEpoch();

        emit connectionStatusChanged(portName);
    } else {
        const QString errMsg = QStringLiteral("serial open failed: %1").arg(m_serial->errorString());
        emit errorMessage(errMsg);
        emit retestSerialPort();
    }
}

void SerialManager::onScanTimeout()
{
    emit errorMessage(QStringLiteral("serial scan timeout"));
    emit retestSerialPort();
}

void SerialManager::onWorkerError(const QString &msg)
{
    emit errorMessage(msg);
}

bool SerialManager::validateFrame(const QByteArray &frame) const
{
    return frame.size() == FRAME_TOTAL_LEN && frame.startsWith(FRAME_HEADER);
}

void SerialManager::handleReadyRead()
{
    const QByteArray newData = m_serial->readAll();
    if (newData.isEmpty()) {
        return;
    }

    {
        QMutexLocker locker(&m_bufferMutex);
        m_lastDataMs = QDateTime::currentMSecsSinceEpoch();
        m_buffer.append(newData);

        while (true) {
            if (m_buffer.size() < FRAME_HEADER_LEN) {
                m_packetLossCount++;
                break;
            }

            int headerPos = -1;
            for (int i = 0; i <= m_buffer.size() - FRAME_HEADER_LEN; ++i) {
                if (m_buffer.mid(i, FRAME_HEADER_LEN).startsWith(FRAME_HEADER)) {
                    headerPos = i;
                    break;
                }
            }

            if (headerPos == -1) {
                m_buffer.clear();
                m_invalidFrameCount++;
                break;
            }

            if (headerPos > 0) {
                m_buffer.remove(0, headerPos);
                continue;
            }

            if (m_buffer.size() < FRAME_TOTAL_LEN) {
                m_packetLossCount++;
                break;
            }

            const QByteArray fullFrame = m_buffer.left(FRAME_TOTAL_LEN);
            if (!validateFrame(fullFrame)) {
                m_buffer.remove(0, 1);
                m_invalidFrameCount++;
                continue;
            }

            const QByteArray payload3200 = fullFrame.mid(FRAME_HEADER_LEN, FRAME_VALID_DATA_LEN);
            if (payload3200.size() != FRAME_VALID_DATA_LEN) {
                m_buffer.remove(0, 1);
                m_invalidFrameCount++;
                continue;
            }

            if (m_saveRawEnabled && !m_rawSaveFilePath.isEmpty()) {
                appendRawFrameToFile(fullFrame);
            }

            emit rawFrameReady(fullFrame);
            emit framePayloadReady(payload3200);

            m_buffer.remove(0, FRAME_TOTAL_LEN);
            m_invalidFrameCount = 0;
            m_packetLossCount = 0;
        }
    }

    if (m_invalidFrameCount >= MAX_INVALID_FRAME) {
        if (m_readTimer) {
            m_readTimer->stop();
        }

        if (m_serial->isOpen()) {
            m_serial->close();
        }

        {
            QMutexLocker locker(&m_bufferMutex);
            m_buffer.clear();
        }

        emit retestSerialPort();
        emit errorMessage(QStringLiteral("serial frame validation failed"));

        m_invalidFrameCount = 0;
        m_packetLossCount = 0;
    }
}

void SerialManager::handleSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || error == QSerialPort::TimeoutError) {
        return;
    }

    emit errorMessage(QStringLiteral("serial port error: %1").arg(m_serial->errorString()));

    if (m_readTimer) {
        m_readTimer->stop();
    }

    if (m_serial->isOpen()) {
        m_serial->close();
    }

    {
        QMutexLocker locker(&m_bufferMutex);
        m_buffer.clear();
    }

    emit retestSerialPort();
}

void SerialManager::checkDataTimeout()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastDataMs > 3000) {
        QMutexLocker locker(&m_bufferMutex);
        m_buffer.clear();
        m_invalidFrameCount = MAX_INVALID_FRAME;
    }
}

void SerialManager::appendRawFrameToFile(const QByteArray &fullFrame)
{
    QFile file(m_rawSaveFilePath);
    if (!file.open(QIODevice::Append | QIODevice::Text)) {
        emit errorMessage(QStringLiteral("raw frame save failed: %1").arg(file.errorString()));
        return;
    }

    QTextStream stream(&file);
    const QString timeStr = QDateTime::currentDateTime().toString(QStringLiteral("[yyyy-MM-dd HH:mm:ss:zzz]"));
    const QString hexStr = fullFrame.toHex(' ').toUpper();
    stream << timeStr << ": " << hexStr << "\n";
}
