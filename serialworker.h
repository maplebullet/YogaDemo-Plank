#ifndef SERIALWORKER_H
#define SERIALWORKER_H

#include <QObject>
#include <QMutex>
#include <QTimer>
#include <QtSerialPort/QSerialPort>
#include <QtSerialPort/QSerialPortInfo>

#include "SerialConfig.h"
#include "log.h"

class SerialWorker : public QObject
{
    Q_OBJECT

public:
    explicit SerialWorker(QObject *parent = nullptr);
    ~SerialWorker();

public slots:
    void startScanning();
    void stopProcessing();
    void slotRetestSerialPort();

signals:
    void portFound(const QString &portName);
    void workConnectionError(const QString &message);
    void scanTimeout();

private slots:
    void handleError(QSerialPort::SerialPortError error);
    void scanOnce();

private:
    bool validateFrame(const QByteArray &data) const;
    void checkReconnectLimit();

    QSerialPort *m_serial = nullptr;
    QTimer *m_scanTimer = nullptr;
    bool m_connected = false;

    int m_reconnectAttempts = 0;
    QMutex m_serialMutex;
};

#endif // SERIALWORKER_H
