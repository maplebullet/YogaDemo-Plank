#ifndef SERIALMANAGER_H
#define SERIALMANAGER_H

#include <QObject>
#include <QThread>
#include <QByteArray>
#include <QMutex>
#include <QTimer>
#include <QtSerialPort/QSerialPort>
#include <QtSerialPort/QSerialPortInfo>

#include "SerialConfig.h"
#include "log.h"
#include "serialworker.h"

class SerialWorker;

class SerialManager : public QObject
{
    Q_OBJECT

public:
    explicit SerialManager(QObject *parent = nullptr);
    ~SerialManager();

    Q_INVOKABLE void startMonitoring();
    Q_INVOKABLE void stopMonitoring();

    void setSaveRawEnabled(bool enabled);
    void setRawSaveFilePath(const QString &filePath);

signals:
    void connectionStatusChanged(const QString &message);
    void errorMessage(const QString &message);
    void retestSerialPort();
    void rawFrameReady(const QByteArray &fullFrame);
    void framePayloadReady(const QByteArray &payload3200);
    void signalDestroyWorker();

private slots:
    void obtainedSerialPortInformation(const QString &portName);
    void onScanTimeout();
    void onWorkerError(const QString &msg);
    void handleReadyRead();
    void handleSerialError(QSerialPort::SerialPortError error);
    void checkDataTimeout();

private:
    bool validateFrame(const QByteArray &frame) const;
    void appendRawFrameToFile(const QByteArray &fullFrame);

    SerialWorker *m_serialWorker = nullptr;
    QThread *m_workerThread = nullptr;
    QSerialPort *m_serial = nullptr;
    QTimer *m_readTimer = nullptr;

    QMutex m_serialMutex;
    QMutex m_bufferMutex;

    QByteArray m_buffer;
    qint64 m_lastDataMs = 0;
    int m_invalidFrameCount = 0;
    int m_packetLossCount = 0;

    bool m_saveRawEnabled = false;
    QString m_rawSaveFilePath;
};

#endif // SERIALMANAGER_H
