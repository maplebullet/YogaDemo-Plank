#include "serialworker.h"

#include <QDebug>
#include <QMutexLocker>

SerialWorker::SerialWorker(QObject *parent)
    : QObject(parent)
{
    m_serial = new QSerialPort(this);
    m_scanTimer = new QTimer(this);
    m_scanTimer->setInterval(SCAN_TIMER_INTERVAL);

    connect(m_scanTimer, &QTimer::timeout,
            this, &SerialWorker::scanOnce);
    connect(m_serial, &QSerialPort::errorOccurred,
            this, &SerialWorker::handleError);
}

SerialWorker::~SerialWorker()
{
    stopProcessing();
}

void SerialWorker::startScanning()
{
    QMutexLocker locker(&m_serialMutex);
    if (m_scanTimer->isActive()) {
        return;
    }

    m_reconnectAttempts = 0;
    m_connected = false;
    m_scanTimer->start();
    LOG_DEBUG(QStringLiteral("[SerialWorker] scan started"));
}

void SerialWorker::stopProcessing()
{
    QMutexLocker locker(&m_serialMutex);

    if (m_scanTimer) {
        m_scanTimer->stop();
    }

    if (m_serial && m_serial->isOpen()) {
        m_serial->close();
    }

    m_connected = false;
    LOG_DEBUG(QStringLiteral("[SerialWorker] scan stopped"));
}

void SerialWorker::slotRetestSerialPort()
{
    stopProcessing();
    startScanning();
}

void SerialWorker::checkReconnectLimit()
{
    if (m_reconnectAttempts <= MAX_RECONNECT_ATTEMPTS) {
        return;
    }

    if (m_scanTimer) {
        m_scanTimer->stop();
    }

    emit scanTimeout();
    emit workConnectionError(QStringLiteral("serial scan timeout"));
    LOG_DEBUG(QStringLiteral("[SerialWorker] scan timeout"));
}

bool SerialWorker::validateFrame(const QByteArray &data) const
{
    return data.size() >= FRAME_TOTAL_LEN && data.startsWith(FRAME_HEADER);
}

void SerialWorker::handleError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || error == QSerialPort::TimeoutError) {
        return;
    }

    const QString errStr = m_serial->errorString();
    if (errStr.contains(QStringLiteral("access denied"), Qt::CaseInsensitive)
        || errStr.contains(QStringLiteral("cannot open"), Qt::CaseInsensitive)) {
        LOG_DEBUG(QStringLiteral("[SerialWorker] ignored occupied port %1: %2")
                      .arg(m_serial->portName(), errStr));
        return;
    }

    const QString errMsg = QStringLiteral("serial worker error: %1").arg(errStr);
    emit workConnectionError(errMsg);
    LOG_DEBUG(errMsg);

    stopProcessing();
    startScanning();
}

void SerialWorker::scanOnce()
{
    QMutexLocker locker(&m_serialMutex);
    if (m_connected) {
        return;
    }

    const auto ports = QSerialPortInfo::availablePorts();
    if (ports.isEmpty()) {
        ++m_reconnectAttempts;
        checkReconnectLimit();
        return;
    }

    for (const auto &port : ports) {
        const QString portDesc = port.description().toLower();
        const QString portManu = port.manufacturer().toLower();
        const bool isBluetoothPort = portDesc.contains(QStringLiteral("bluetooth"))
                                     || portManu.contains(QStringLiteral("bluetooth"));
        if (isBluetoothPort || port.isNull() || port.portName().isEmpty()) {
            continue;
        }

        if (m_serial->isOpen()) {
            m_serial->close();
        }

        m_serial->setPort(port);
        m_serial->setBaudRate(BAUD_RATE);
        m_serial->setDataBits(DATA_BITS);
        m_serial->setParity(PARITY);
        m_serial->setStopBits(STOP_BITS);
        m_serial->setFlowControl(QSerialPort::NoFlowControl);

        if (!m_serial->open(QIODevice::ReadWrite)) {
            const QString errStr = m_serial->errorString();
            if (!errStr.contains(QStringLiteral("access denied"), Qt::CaseInsensitive)
                && !errStr.contains(QStringLiteral("cannot open"), Qt::CaseInsensitive)) {
                LOG_DEBUG(QStringLiteral("[SerialWorker] open failed %1: %2")
                              .arg(port.portName(), errStr));
            }
            continue;
        }

        m_serial->clear();
        const bool hasData = m_serial->waitForReadyRead(200);
        const QByteArray data = hasData ? m_serial->readAll() : QByteArray();

        if (validateFrame(data)) {
            m_connected = true;
            m_scanTimer->stop();
            m_reconnectAttempts = 0;
            m_serial->close();
            emit portFound(port.portName());
            return;
        }

        m_serial->close();
    }

    ++m_reconnectAttempts;
    checkReconnectLimit();
}
