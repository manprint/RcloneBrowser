#pragma once

#include "pch.h"
#include "ui_job_widget.h"

class TransferMonitor;

class JobWidget : public QWidget {
  Q_OBJECT

public:
  JobWidget(QProcess *process, const QString &info, const QStringList &args,
            const QString &source, const QString &dest, const QString &uniqueID,
            const QString &transferMode, const QString &requestId,
            QWidget *parent = nullptr);
  ~JobWidget();

  void showDetails();
  bool isRunning = true;
  QDateTime getStartDateTime();
  QString getStatus();
  // The texts the Jobs filter searches (#21), read live.
  QStringList filterFields() const;

  TransferMonitor *monitor() const { return mMonitor; }
  // Writes a rendered text log of the job (rclone --log-file). Call before the
  // process starts.
  void setLogFile(const QString &path);
  // Takes an open job log (job_log.h) the output goes to, instead of
  // setLogFile. Call before the process starts.
  void setJobLog(QFile *file);
  // The command of the job as the user would type it in the native shell.
  QString command() const { return mCommand; }
  // Tells the user which logging options the app dropped from the command.
  void noteIgnoredArgs(const QStringList &ignored);
  // Tells the user that the job log could not be written.
  void noteLogProblem(const QString &error);

public slots:
  void cancel();
  // Asks rclone to end without waiting for it (not on Windows, where a console
  // program cannot be asked): it aborts its multipart uploads, removes the
  // partial files and releases the lock of bisync. cancel() calls it too.
  void requestStop();
  QString getUniqueID();
  QString getRequestId();
  QString getTransferMode();

signals:
  void finished(const QString &info, const QString &jobFinalStatus);
  void closed();
  // the user asked for the same transfer again (the job has ended)
  void restartRequested();

private:
  Ui::JobWidget ui;

  QProcess *mProcess;
  // runs since requestStop()
  QElapsedTimer mStopAsked;
  TransferMonitor *mMonitor = nullptr;
  QFile *mLogFile = nullptr;

  // the command of the job as the user would type it in the native shell
  QString mCommand;
  QHash<QString, QLabel *> mActive;

  QString mUniqueID = "";
  QString mTransferMode = "";
  QString mRequestId = "";
  QString mJobFinalStatus = "";

  // 0 - running, 1 - finished, 2 - error
  QString mStatus = "0_transfer_running";

  QDateTime mStartDateTime = QDateTime::currentDateTime();
  QDateTime mFinishDateTime;
  void updateProgress(const QString &name, int value, const QString &toolTip);
  void updateStartFinishInfo();
  void closeLogFile(const QString &status);
  void appendOutputLine(const QString &text);
  void consumeProcessOutput(bool final);
  void removeProgressRow(QLabel *label);
  void clearProgressRows();
  void reserveProgressArea();

  // grid row of the per-file progress area and its minimum height (#169)
  int mProgressRow = 0;
  QWidget *mProgressStrut = nullptr;
  int mProgressReserve = 0;
};
