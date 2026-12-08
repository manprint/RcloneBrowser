#pragma once
#include <QtCore>

// Automatic job log files (Preferences > "Save the output of every transfer
// and mount to a log file"): one file per job in <config dir>/logs, written
// through the same redaction as the job window (output_redaction.h).

struct JobLogSettings {
  bool enabled = false; // Settings/jobLogs
  int keepDays = 30;    // Settings/jobLogsKeepDays; 0 keeps every file
};

JobLogSettings jobLogSettings();

// <config dir>/logs (GetConfigDir()); not created here.
QString jobLogDir();

// A new file name in `dir` for a job of `kind` ("transfer", "mount", ...)
// started at `start`: "<yyyyMMdd-HHmmss>-<kind>-<name>.log". `name` is reduced
// to letters, digits, '-', '_' and '.', runs of anything else become one '_',
// and it is cut to 60 characters; an empty result is left out. When the file
// exists already, "-2", "-3", ... is put before ".log".
QString newJobLogPath(const QString &dir, const QString &kind,
                      const QString &name, const QDateTime &start);

// Removes the "*.log" files directly in `dir` that were last modified more than
// `days` days before `now`. Nothing is removed when days <= 0. Returns the
// number of files removed.
int pruneJobLogs(const QString &dir, int days, const QDateTime &now);

// Opens (creating `dir` when needed) a new log file for a job and writes its
// header line. Returns null, with the reason in *error, when the file cannot
// be written. The caller owns the file.
QFile *openJobLog(const QString &kind, const QString &name,
                  const QString &command, QString *error);

// The last line of a job log: "# <status> at <ISO date>".
QString jobLogTrailer(const QString &status, const QDateTime &when);
