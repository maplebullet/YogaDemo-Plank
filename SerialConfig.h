#ifndef SERIALCONFIG_H
#define SERIALCONFIG_H

#include <QtSerialPort/QSerialPort>
#include <QString>

#define BAUD_RATE  QSerialPort::Baud115200
#define DATA_BITS  QSerialPort::Data8
#define PARITY     QSerialPort::NoParity
#define STOP_BITS  QSerialPort::OneStop

#define FRAME_HEADER          "\x5A\x01\x95\x6C\x00\x02"
#define FRAME_HEADER_LEN      6
#define FRAME_TAIL_LEN        0
#define FRAME_VALID_DATA_LEN  3200
#define FRAME_TOTAL_LEN       (FRAME_HEADER_LEN + FRAME_VALID_DATA_LEN)

#define MAX_INVALID_FRAME         20
#define MAX_RECONNECT_ATTEMPTS    20
#define READ_TIMER_INTERVAL       50
#define SCAN_TIMER_INTERVAL       1000

#endif // SERIALCONFIG_H
