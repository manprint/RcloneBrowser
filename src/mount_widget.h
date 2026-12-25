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
  // The files the VFS cache of the mount had still to upload when it was last
  // asked, 0 also when nothing is known (no --rc, no disk cache).
  int pendingUploads() const { return mPendingUploads; }
  // How long the post-mount script waits for the mount after rclone reported
  // its rc address, on systems where the mount can be seen.
  void setScriptWaitLimit(int ms) { mScriptWaitMs = ms; }
  // This mount replaces one which ended by itself: it counts as lost also when
  // it ends before the folder is mounted (the network may still be down).
  void setReplacesLost() { mReplacesLost = true; }

public slots:
  void cancel();
  // Unmounts also when programs still use the mount (fuseForceUnmountCommand).
  void forceUnmount();
  // The folder is mounted: shows it and starts the post-mount script.
  void showMounted();
  QString getUniqueID();
  QString getUnmountingError();

signals:
  void finished();
  void closed();
  // the user wants an ended mount again, with the same arguments
  void remountRequested();
  // rclone ended by itself, not after an unmount and not because it was told
  // to; comes after finished(), when the folder is free again
  void lost();

private:
  Ui::MountWidget ui;

  // the folder was found mounted, or this system cannot tell
  bool mMounted = false;
  bool mUnmounting = false;
  // rclone was told to end by us, not by the unmount
  bool mStopped = false;
  bool mReplacesLost = false;
  // the mount point without links, and how many file systems were mounted there
  // before this one (mountsAt)
  QString mMountPath;
  int mMountsBefore = -1;
  // asks for the mount until it is there
  QTimer *mReadyTimer;
  // asks for the pending uploads while the mount runs
  QTimer *mUploadsTimer;
  int mPendingUploads = 0;
  // the question before the unmount is being prepared
  bool mAsking = false;
  int mScriptWaitMs = 60000;
  QString mScript;
  QString mFolder;
  // the rc address a fixed --rc-addr port gives, for a mount whose output
  // never names it (--log-file, --log-level ERROR)
  QUrl mFixedRcUrl;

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
  // rc error on Windows) and `reason`, what the program printed
  void showUnmountFailed(const QString &code, const QString &reason);
  void setRcUrl(const QUrl &url);
  void checkMounted();
  void startScript();
  void askUploads(int timeoutMs, const std::function<void()> &done);
  void askUnmount();
  void beginUnmount();
#if !defined(Q_OS_WIN32)
  void runUnmount(const QStringList &command);
#endif
  // whether this end of rclone is one the user did not ask for
  bool isLost(int status, QProcess::ExitStatus exitStatus) const;
  // emits lost() once the dead mount rclone left behind is gone
  void reportLost();
  // the folder is free: rclone has nothing left to do and must end
  void endAfterUnmount();
};
