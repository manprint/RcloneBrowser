#pragma once

#include "pch.h"
#include "rc_client.h"
#include "ui_mount_widget.h"

class MountWidget : public QWidget {
  Q_OBJECT

public:
  MountWidget(QProcess *process, const QString &remote, const QString &folder,
              const QStringList &args, const QString &script,
              const QString &uniqueID, const QString &info,
              QWidget *parent = nullptr);
  ~MountWidget();
  bool isRunning = true;
  QDateTime getStartDateTime();
  QString getStatus();
  // The texts the Jobs filter searches (#21), read live.
  QStringList filterFields() const;
  // The credentials the mount process got through its environment (I-5) and
  // whether it runs with --rc. Call before the mount prints its rc endpoint.
  void setRcCredentials(const RcCredentials &creds, bool rcEnabled);
  // Takes an open job log (job_log.h): the output of rclone and of the
  // post-mount script go to it too. Call before the process starts.
  void setJobLog(QFile *file);
  // Tells the user that the job log could not be written.
  void noteLogProblem(const QString &error);
  // The command of the mount as the user would type it in the native shell.
  QString command() const { return mCommand; }

public slots:
  void cancel();
  QString getUniqueID();
  QString getUnmountingError();

signals:
  void finished();
  void closed();

private:
  Ui::MountWidget ui;

  bool mScriptRunning = false;
  bool mScriptStarted = false;

  QProcess *mProcess;
  // the post-mount script, a child of the widget: started at most once, and
  // killed with the widget (it used to be a parentless process, never freed)
  QProcess *mScriptProcess = nullptr;

  QString mUnmountingError = "0";
  QString mRcPort = "0";
  RcCredentials mRcCredentials;
  bool mRcEnabled = false;
  RcClient *mRc;
  QUrl mRcUrl;
  // the command as the user would type it in the native shell
  QString mCommand;
  QString mUniqueID = "";

  // 0 - running, 1 - finished, 2 - error
  // we add "z" to make mounts listed after transfers
  QString mStatus = "0_zmount_mounted";

  QDateTime mStartDateTime = QDateTime::currentDateTime();
  QDateTime mFinishDateTime;
  void updateStartFinishInfo();
  // shows a line of rclone's (or, with script, the script's) output, without
  // the rc credentials, and writes it to the job log
  void appendOutput(const QString &line, bool script);
  QFile *mLogFile = nullptr;
  // the unmount failed with `code` (exit status of umount/fusermount, or an
  // rc error on Windows)
  void showUnmountFailed(const QString &code);
};
