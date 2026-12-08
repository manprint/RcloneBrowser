#include "job_log.h"

#include "utils.h"

namespace {

QString sanitizedName(const QString &name) {
  QString out;
  bool lastWasSeparator = false;
  for (const QChar c : name) {
    const bool keep = (c.unicode() < 128 && c.isLetterOrNumber()) ||
                      c == QLatin1Char('-') || c == QLatin1Char('_') ||
                      c == QLatin1Char('.');
    if (keep) {
      out.append(c);
      lastWasSeparator = false;
    } else if (!lastWasSeparator) {
      out.append(QLatin1Char('_'));
      lastWasSeparator = true;
    }
  }
  // no leading dots or separators (a hidden file, "..")
  while (out.startsWith(QLatin1Char('.')) || out.startsWith(QLatin1Char('_'))) {
    out.remove(0, 1);
  }
  out = out.left(60);
  while (out.endsWith(QLatin1Char('_')) || out.endsWith(QLatin1Char('.'))) {
    out.chop(1);
  }
  return out;
}

} // namespace

JobLogSettings jobLogSettings() {
  auto settings = GetSettings();
  JobLogSettings s;
  s.enabled = settings->value("Settings/jobLogs", false).toBool();
  bool ok = false;
  const int days = settings->value("Settings/jobLogsKeepDays", 30).toInt(&ok);
  s.keepDays = ok && days >= 0 ? days : 30;
  return s;
}

QString jobLogDir() { return GetConfigDir().filePath(QStringLiteral("logs")); }

QString newJobLogPath(const QString &dir, const QString &kind,
                      const QString &name, const QDateTime &start) {
  QString base = start.toString(QStringLiteral("yyyyMMdd-HHmmss")) +
                 QLatin1Char('-') + sanitizedName(kind);
  const QString cleanName = sanitizedName(name);
  if (!cleanName.isEmpty()) {
    base += QLatin1Char('-') + cleanName;
  }
  const QDir d(dir);
  QString path = d.filePath(base + QStringLiteral(".log"));
  for (int n = 2; QFileInfo::exists(path); ++n) {
    path = d.filePath(base + QStringLiteral("-%1.log").arg(n));
  }
  return path;
}

int pruneJobLogs(const QString &dir, int days, const QDateTime &now) {
  if (days <= 0) {
    return 0;
  }
  const QDateTime limit = now.addDays(-days);
  int removed = 0;
  const QFileInfoList files =
      QDir(dir).entryInfoList(QStringList{QStringLiteral("*.log")},
                              QDir::Files | QDir::NoDotAndDotDot);
  for (const QFileInfo &file : files) {
    if (file.lastModified() < limit && QFile::remove(file.absoluteFilePath())) {
      ++removed;
    }
  }
  return removed;
}

QFile *openJobLog(const QString &kind, const QString &name,
                  const QString &command, QString *error) {
  const QString dir = jobLogDir();
  if (!QDir().mkpath(dir)) {
    if (error) {
      *error = QStringLiteral("cannot create the folder %1")
                   .arg(QDir::toNativeSeparators(dir));
    }
    return nullptr;
  }
  const QDateTime now = QDateTime::currentDateTime();
  auto *file = new QFile(newJobLogPath(dir, kind, name, now));
  if (!file->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
    if (error) {
      *error = QStringLiteral("%1: %2").arg(
          QDir::toNativeSeparators(file->fileName()), file->errorString());
    }
    delete file;
    return nullptr;
  }
  file->write((QStringLiteral("# Rclone Browser %1 log ").arg(kind) +
               now.toString(Qt::ISODate) + QStringLiteral(": ") + command +
               QLatin1Char('\n'))
                  .toUtf8());
  file->flush();
  return file;
}

QString jobLogTrailer(const QString &status, const QDateTime &when) {
  return QStringLiteral("# %1 at %2").arg(status, when.toString(Qt::ISODate));
}
