#ifndef LOG_H
#define LOG_H

#include <QObject>
#include <QMutex>
#include <QString>

enum LogLevel {
    DEBUGLevel = 0,
    INFOLevel = 1,
    WARNINGLevel = 2,
    ERRORLevel = 3,
    CRITICALLevel = 4
};

class log : public QObject
{
    Q_OBJECT

public:
    log();
    ~log();

    log(const log&) = delete;
    log& operator=(const log&) = delete;

    static log& instance()
    {
        static log logger;
        return logger;
    }

    void setLogFile(const QString &filename);
    void setConsoleOutputEnabled(bool enabled);
    void setMinLogLevel(LogLevel level);
    void writeLog(LogLevel level, const QString &message);
    void clearLog();

private:
    QString levelToString(LogLevel level) const;

    mutable QMutex m_mutex;
    QString m_logFile;
    bool m_consoleOutput = true;
    LogLevel m_minLogLevel = DEBUGLevel;
};

#define LOG_DEBUG(message)    log::instance().writeLog(DEBUGLevel, message)
#define LOG_INFO(message)     log::instance().writeLog(INFOLevel, message)
#define LOG_WARNING(message)  log::instance().writeLog(WARNINGLevel, message)
#define LOG_ERROR(message)    log::instance().writeLog(ERRORLevel, message)
#define LOG_CRITICAL(message) log::instance().writeLog(CRITICALLevel, message)

#endif // LOG_H
