#pragma once
#include <QtCore>

// Keeps a Linux computer awake while transfers run, through systemd-inhibit.
// Its helper process ends with the app, also when the app is killed: it reads
// a pipe of the app until this is closed. Nothing happens without systemd.
// Windows and macOS have calls of their own for this (MainWindow).
class SleepInhibitor {
public:
  // `program` is another systemd-inhibit (for the tests)
  explicit SleepInhibitor(const QString &program = QString());
  ~SleepInhibitor();
  SleepInhibitor(const SleepInhibitor &) = delete;
  SleepInhibitor &operator=(const SleepInhibitor &) = delete;

  // start() while it is held and stop() while it is not do nothing
  void start();
  void stop();
  bool isHeld() const;

  // the arguments of systemd-inhibit
  static QStringList arguments();

private:
  QString mProgram;
  QPointer<QProcess> mHelper;
};
