#pragma once

#include "pch.h"
#include "rclone_log.h"
#include "serve_log.h"
#include "serve_manager.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

// One `rclone serve` in the Jobs list (like MountWidget for mounts). The daemon
// is the source of truth: the owner (MainWindow) drives the state with the
// mark*() methods. The widget holds ServeParams, password included, only in
// memory (I-2) and never logs them.
class ServeJobWidget : public QWidget {
  Q_OBJECT

public:
  enum class State { Starting, Serving, Finished, Error };

  // displayType: "webdav-webui" for that flavor, else entry.type. Empty
  // params.type = adopted serve (no Restart).
  ServeJobWidget(const ServeEntry &entry, const QString &displayType,
                 const ServeParams &params, QWidget *parent = nullptr);

  bool isRunning = true; // State Starting or Serving (MountWidget convention)
  State state() const;
  QDateTime getStartDateTime();
  // "0_zserve_starting" | "0_zserve_serving" | "1_zserve_finished" |
  // "1_zserve_error"
  QString getStatus();
  // The texts the Jobs filter searches, read live.
  QStringList filterFields() const; // {displayType, entry.fs, serveUrl(entry)}
  QString serveId() const;          // "" while Starting after a restart
  QString fs() const;
  ServeParams params() const;
  bool canRestart() const; // !params.type.isEmpty()
  void adoptParams(const ServeParams &p, const QString &displayType);
  // Finished/Error -> Starting, only when canRestart(); the id is cleared and
  // isRunning is true. Any other state: no-op.
  void markStarting();
  // Starting/Serving -> Serving with e (new id/addr, start time now). Serving
  // with the same id only updates the address, without a signal. Finished and
  // Error: no-op.
  void markRunning(const ServeEntry &e);
  // Starting/Serving -> Finished, emits finished() once; else no-op.
  void markFinished(const QString &reason);
  // Starting -> Error, emits finished(); else no-op.
  void markStartFailed(const QString &message);
  // Serving only: writes "Serving on <url> (<id>)" and the options that were
  // not used, and starts the stats (statsRequested() at once). markRunning()
  // calls it; the owner calls it for a widget created Serving, once its
  // signals are connected.
  void announceServing();

  // What serve_log.h matches the daemon's log lines against: the rc type
  // (webdav for webdav-webui), and the id and address once rclone answered.
  ServeLogTarget logTarget() const;
  // A line of the daemon's log that belongs to this serve, shown in the
  // output panel ("Show Output") as rclone writes it in text form; the
  // serve's user and password are masked. A Log line below the level of the
  // serve's options (params.options.output.logLevel) is dropped.
  void appendRcloneLog(const RcloneLogEvent &event);
  // The backend's core/stats while Serving with --stats: the first answer
  // after markRunning() is the baseline, each later one gives a stats line
  // (serveStatsText of the difference) at the stats log level.
  void appendStats(const RcloneStats &stats);
  // A line of Rclone Browser's own (start, stop, the end), masked the same.
  void appendOutput(const QString &line);

  // The files its VFS cache has still to upload, as last told by
  // setPendingUploads(); 0 unless Serving.
  int pendingUploads() const;
  void setPendingUploads(int files);

public slots:
  // Serving: emit stopRequested(id), disable, text "  Stopping".
  // Finished/Error: emit closed(). Starting (or already stopping): no-op.
  void cancel();
  // What the Stop button does: cancel(), after a question when files of the
  // cache are not uploaded yet.
  void askStop();

signals:
  void stopRequested(const QString &id);
  void restartRequested();
  void openUrlRequested(const QUrl &url);
  void finished();
  void closed();
  // Serving with --stats: right after markRunning() (the baseline) and then
  // at every interval, until the serve ends. The owner answers with
  // appendStats().
  void statsRequested();
  // While Serving, at a slow interval and only for a serve that can write: the
  // owner answers with setPendingUploads().
  void uploadsRequested();

private:
  void applyState();
  void startStats();
  void applyEntry();
  void applyDisplayType();
  void updateStartFinishInfo();
  void showMessage(const QString &text);
  QString iconPath(const QString &name) const;

  ServeEntry mEntry;
  QString mDisplayType;
  ServeParams mParams;
  State mState = State::Serving;
  bool mStopping = false;
  bool mWhiteIcons = false;
  QDateTime mStartDateTime = QDateTime::currentDateTime();
  QDateTime mFinishDateTime;

  QToolButton *mShowDetails;
  QLineEdit *mInfo;
  QToolButton *mCopyUrl;
  QToolButton *mOpenBrowser;
  QToolButton *mRestart;
  QToolButton *mCancel;
  QWidget *mDetails;
  QLineEdit *mType;
  QLineEdit *mSource;
  QLineEdit *mUrl;
  QLineEdit *mAddress;
  QLineEdit *mOptions;
  QTimer *mStatsTimer;
  QTimer *mUploadsTimer;
  int mPendingUploads = 0;
  // the last stats written, without the time: an idle serve does not repeat it
  RcloneStats mLastStats;
  bool mHaveLastStats = false;
  bool mHaveStatsBaseline = false;
  RcloneStats mStatsBaseline;
  QLabel *mStartFinishInfo;
  QToolButton *mShowOutput;
  QPlainTextEdit *mOutput;
  QLabel *mMessage;
};
