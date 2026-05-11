#include "log.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QtDebug>

log::log()
{
    const QString timeStr = QDateTime::currentDateTime().toString("yyyy_MM_dd_hh_mm_ss");
    m_logFile = QCoreApplication::applicationDirPath() + "/logDir/" + timeStr + ".txt";

    QDir dir = QFileInfo(m_logFile).dir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    clearLog();
}

log::~log()
{
}

void log::setLogFile(const QString &filename)
{
    QMutexLocker locker(&m_mutex);
    m_logFile = filename;
}

void log::setConsoleOutputEnabled(bool enabled)
{
    QMutexLocker locker(&m_mutex);
    m_consoleOutput = enabled;
}

void log::setMinLogLevel(LogLevel level)
{
    QMutexLocker locker(&m_mutex);
    m_minLogLevel = level;
}

QString log::levelToString(LogLevel level) const
{
    switch (level) {
    case DEBUGLevel:    return "DEBUG";
    case INFOLevel:     return "INFO";
    case WARNINGLevel:  return "WARN";
    case ERRORLevel:    return "ERROR";
    case CRITICALLevel: return "CRITICAL";
    default:            return "UNKNOWN";
    }
}

void log::writeLog(LogLevel level, const QString &message)
{
    if (level < m_minLogLevel) {
        return;
    }

    QMutexLocker locker(&m_mutex);

    const QString levelStr = levelToString(level);
    const QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    const QString logEntry = QString("[%1] [%2] %3").arg(timestamp, levelStr, message);

    QFile file(m_logFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append)) {
        QTextStream stream(&file);
        stream << logEntry << Qt::endl;
        file.close();
    }

    if (m_consoleOutput) {
        QTextStream out(stdout);
        out << logEntry << Qt::endl;
    }
}

void log::clearLog()
{
    QMutexLocker locker(&m_mutex);

    QFile file(m_logFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        stream << "============== Log Started ==============\n";
        stream << "Application: " << QCoreApplication::applicationName() << "\n";
        stream << "Version: " << QCoreApplication::applicationVersion() << "\n";
        stream << "Timestamp: " << QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss") << "\n";
        stream << "=========================================\n\n";
        file.close();
    }
}
