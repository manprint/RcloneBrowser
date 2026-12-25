#include "sleep_inhibitor.h"

SleepInhibitor::SleepInhibitor(const QString &program) : mProgram(program) {}

SleepInhibitor::~SleepInhibitor() {
  if (mHelper) {
    mHelper->disconnect();
    // closes the pipe, which ends the helper; nothing waits longer than this
    mHelper->closeWriteChannel();
    if (!mHelper->waitForFinished(500)) {
      mHelper->kill();
      mHelper->waitForFinished(500);
    }
    delete mHelper;
  }
}

QStringList SleepInhibitor::arguments() {
  return {QStringLiteral("--what=idle:sleep"),
          QStringLiteral("--who=Rclone Browser"),
          QStringLiteral("--why=Transfers are running"),
          QStringLiteral("--mode=block"), QStringLiteral("cat")};
}

void SleepInhibitor::start() {
  if (mHelper) {
    return;
  }
  const QString program =
      mProgram.isEmpty()
          ? QStandardPaths::findExecutable(QStringLiteral("systemd-inhibit"))
          : mProgram;
  if (program.isEmpty()) {
    return;
  }
  auto *helper = new QProcess;
  mHelper = helper;
  // no session, no permission, no logind: the computer may sleep, as before
  helper->setStandardOutputFile(QProcess::nullDevice());
  helper->setStandardErrorFile(QProcess::nullDevice());
  QObject::connect(helper, &QProcess::finished, helper, &QObject::deleteLater);
  QObject::connect(helper, &QProcess::errorOccurred, helper,
                   [helper](QProcess::ProcessError error) {
                     if (error == QProcess::FailedToStart) {
                       helper->deleteLater();
                     }
                   });
  helper->start(program, arguments());
}

void SleepInhibitor::stop() {
  if (!mHelper) {
    return;
  }
  // it deletes itself when it has ended
  mHelper->closeWriteChannel();
  mHelper = nullptr;
}

bool SleepInhibitor::isHeld() const {
  return mHelper && mHelper->state() != QProcess::NotRunning;
}
