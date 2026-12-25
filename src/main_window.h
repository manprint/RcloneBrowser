#pragma once
#include <functional>
#include "icon_cache.h"
#include "job_options.h"
#include "pch.h"
#include "rclone_log.h"
#include "serve_manager.h"
#include "sleep_inhibitor.h"
#include "ui_main_window.h"
#ifdef Q_OS_MACOS
#include "mac_os_power_saving.h"
#endif

class JobWidget;
class MountWidget;
class RcloneDaemon;
class ServeJobWidget;
class ServeManager;
class UpdateChecker;
struct RcloneVersion;

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  MainWindow();
  ~MainWindow();

public slots:
  // asks for the config password (one prompt at a time) and unlocks the rc
  // daemon; reloads the open remote views once the config is readable
  void ensureRcUnlocked();

  // starts `rclone serve` through the rc daemon; the serve appears in the Jobs
  // tab when it is up. Without a running daemon only a status bar message.
  void startServe(const ServeParams &p);

private slots:
  void rcloneGetVersion();
  void rcloneConfig();
  // native remote dialog (Create) when the rc daemon runs, else rcloneConfig()
  void openRemoteConfig();
  // native remote dialog (Update mode) for `name`
  void editRemote(const QString &name);
  // context menu of the remotes list: Edit remote and Advanced (terminal)
  void showRemotesMenu(const QPoint &pos);
  // asks how to serve `fs` ("remote:path") and starts it
  void openServeDialog(const QString &fs);
  void rcloneListRemotes();
  void listTasks();

  void addTransfer(const QString &message, const QString &source,
                   const QString &dest, const QStringList &args,
                   const QString &uniqueId, const QString &transferMode,
                   const QString &requestId);
  // fileName replaces "$file_name" in the player command (SplitStreamCommand)
  void addStream(const QString &remote, const QString &stream,
                 const QString &remoteType, const QString &fileName);

  // returns the widget of the mount in the Jobs tab
  MountWidget *addNewMount(const QString &remote, const QString &folder,
                           const QString &remoteType, const QStringList &args,
                           const QString &script, const QString &uniqueId,
                           const QString &info);

  void addScheduler(const QString &taskId, const QString &taskName,
                    const QStringList &args);

  void addSavedTransfer(const QString &uniqueId, bool dryRun, bool addToQueue);

  void runScript(const QString &script);

  void slotCloseTab(int index);

  bool saveQueueFile(void);
  bool saveSchedulerFile(void);

  void autoStartMounts(void);
  // autoStartMounts() once: when the start delay is over and the config was
  // read, i.e. any question for its password has been answered
  void autoStartMountsWhenReady();

  // quit RB but only when all processes finished
  void quitApp(void);

private:
  void showUnsupportedRcloneDialog(const QString &problem);
  // A non-blocking box (rcloneProblemBox, one at a time) that says why rclone
  // cannot be used and offers Preferences, where the path can be changed
  // (#145, #159, #209). Also logs "rclone problem: <text> <path>".
  void showRclonePathProblem(const QString &text);
  void startUpdateChecks(const RcloneVersion &rcloneVersion);

  // stops the rc daemon and waits for it (4 s at most); no-op when not running
  void stopDaemonAndWait();
  // gives GetRclonePassword() to a running daemon, ignoring the reply; `then`
  // runs after it, or at once without a password
  void unlockDaemonSilently(const std::function<void()> &then = {});
  // Runs `then` when the daemon runs: at once, or after its start. A daemon
  // that failed is started again; false (and no `then`) when it was not
  // started yet, i.e. rclone itself is not usable.
  bool withBackend(const std::function<void()> &then);
  // the daemon ended by itself: starts it again shortly, a few times at most
  void restartCrashedDaemon();
  // starts again the serves that ran when the daemon ended (mServesToRestart)
  void restartServes();
  // one round of the ensureRcUnlocked() prompt loop
  void promptRcUnlock(bool wrongPassword);
  // both are created on first use, as children of this window
  ServeManager *serveManager();

  // a serve start waiting for its reply; `widget` is set for a Restart (the
  // widget that goes back to Starting), null for a new serve
  struct PendingServe {
    ServeParams params;
    QPointer<ServeJobWidget> widget;
  };
  ServeJobWidget *addServeJob(const ServeEntry &e, const QString &displayType,
                              const ServeParams &p);
  ServeJobWidget *serveJobById(const QString &id) const;
  QList<ServeJobWidget *> serveJobs() const;
  void onServeStarted(quint64 token, const ServeEntry &e);
  void onServeStartFailed(quint64 token, const QString &message);
  void onServeListChanged(const QVector<ServeEntry> &list);
  // what the widget shows as type: the flavor when there is one, else the type
  static QString serveDisplayType(const ServeParams &p);

  // the constructor body, split in contiguous blocks that run in this order
  void setupPowerSavingAndTitle();
  void setupDaemonAndUpdateChecks();
  void setupWindowAndTheme();
  void setupSettingsDefaults();
  void setupActions();
  void setupInitialStatus();
  void setupPreferences();
  void setupTabClosure();
  void setupMenuActions();
  void setupRemotesTab();
  void setupTasksTab();
  void setupQueueContextMenu();
  void setupJobsTab();
  void setupTasksActions();
  void setupScheduler();
  void setupJobsSorting();
  void setupSchedulerAdd();
  void setupQueue();
  void setupQueueEditing();
  void setupListSignalsAndIcons();
  void setupTabs();
  void setupShortcuts();
  void setupRestoredState();
  void setupTrayAndStartup();

  Ui::MainWindow ui;

  QSystemTrayIcon mSystemTray;
  // Qt 6 removed QSound; QSoundEffect replaces it for the finished-transfer
  // notification chime (only when the Multimedia module is available).
#ifdef RB_HAVE_MULTIMEDIA
  QSoundEffect mNotificationSound;
#endif
  JobWidget *mLastFinished = nullptr;

  // private rclone rcd (also in global.daemon); a child of this window
  RcloneDaemon *mDaemon = nullptr;
  // ensureRcUnlocked() prompt loop is active
  bool mRcUnlockBusy = false;
  // the newest "listremotes" run: an older one still running when the list is
  // refreshed again ends without touching the list (it doubled the remotes)
  quint64 mListRemotesGeneration = 0;
  ServeManager *mServeManager = nullptr;
  QHash<quint64, PendingServe> mPendingServes;
  // the last lines of the daemon's log: a serve's "Server started on <addr>"
  // comes before rclone's answer to serve/start, i.e. before its widget
  QList<RcloneLogEvent> mRecentDaemonLog;
  // rcd logs at DEBUG (options/set) because a serve asked for it
  bool mDaemonDebug = false;
  // the daemon was Running before its last state change
  bool mDaemonRan = false;
  // when it was started again by itself, for the limit in time
  QList<QElapsedTimer> mDaemonRestarts;
  // the same for the mounts which ended by themselves, by folder
  QHash<QString, QList<QElapsedTimer>> mMountRestarts;
  // starts the ended mount again a bit later, not more than three times in ten
  // minutes; `remount` is not called when the mount was closed meanwhile
  void remountLater(MountWidget *mount, const QString &folder,
                    const std::function<void()> &remount);
  void showMountLost(const QString &message);
  // counts one more restart in `restarts`, or returns false when there were
  // three in the last ten minutes
  static bool mayRestart(QList<QElapsedTimer> &restarts);
#if defined(Q_OS_LINUX)
  SleepInhibitor mSleepInhibitor; // held while transfers run
#endif
  // the serves that ended with the daemon; started again with the next one
  QList<QPointer<ServeJobWidget>> mServesToRestart;
  // DEBUG for rcd while a pending or running serve (or `alsoDebug`, a start
  // about to be made) has --log-level DEBUG or -vv, else INFO
  void syncDaemonLogLevel(bool alsoDebug = false);

  bool mAlwaysShowInTray;
  bool mCloseToTray;
  bool mNotifyFinishedTransfers;
  bool mSoundNotif;

  QLabel *mStatusMessage;
  QPointer<QMessageBox> mRcloneProblemBox;

  IconCache mIcons;

  bool mFirstTime = true;
  bool mAutoStartDelayOver = false;
  bool mRemotesListed = false;
  bool mMountsAutoStarted = false;
  UpdateChecker *mRcloneUpdateChecker = nullptr;
  UpdateChecker *mBrowserUpdateChecker = nullptr;
  int mJobCount = 0;

  // keep track of number of active transfers
  int mTransferJobCount = 0;

  // false = Queue Paused, true = Queue running
  bool mQueueStatus = false;

  // number of schedulers
  int mSchedulersCount = 0;
  int mRunningSchedulersCount = 0;

  // number of queued tasks
  int mQueueCount = 0;
  // is queued task running
  bool mQueueTaskRunning = false;

  // make queue logic aware that app is quiting
  // so job is not removed from the queue
  bool mAppQuittingStatus = false;

  // don't sort then stopping all transfers
  bool mDoNotSort = false;

  bool canClose();
  void requestQuit();
  void requestStopTransfers();
  int pendingUploads() const;
  // the question about the running jobs is open
  bool mQuitAsking = false;
  // every job has ended: the window closes for good
  bool mQuitNow = false;
  void closeEvent(QCloseEvent *ev) override;
  // What getConfigPassword() made of a failed rclone run that read the config
  enum class ConfigPasswordResult {
    Retry,             // a password was entered: run rclone again
    Cancelled,         // the prompt was cancelled, or the problem was shown
    NotPasswordProblem // rclone failed for another reason, nothing was shown
  };
  ConfigPasswordResult getConfigPassword(int exitCode,
                                         const QByteArray &stderrBytes);

  // sort QListWidget view/selection
  QList<QListWidgetItem *> sortListWidget(const QList<QListWidgetItem *> &list,
                                          bool sortOrder = false);

  // set screen buttons logic mess in one place
  void setQueueButtons(void);
  void setTasksButtons(void);
  // hides the tasks the Tasks filter does not match (#21)
  void applyTasksFilter();

  void addEmptyJobsMessage();

  void runItem(JobOptionsListWidgetItem *item, const QString &transferMode,
               const QString &requestId, bool dryrun = false);
  // clipboard: the command Run would start, one line per selected task
  void copySelectedTaskCommands();
  // the rclone arguments of a mount task (runItem), and the same plus the
  // default mount options and --config (addNewMount)
  static QStringList mountTaskArgs(const JobOptions &jo);
  static QStringList mountArgsWithDefaults(const QStringList &args);
  void editSelectedTask();
  // #139: a copy of the selected task with a new id and "<description> (copy)"
  void duplicateSelectedTask();
  // the "Ask before running a task" question of Run, Dry run and a job's
  // Restart (#144): true when the user agreed or the preference is off
  bool confirmTaskRun(const QString &title, const QString &question,
                      const QString &names);
  QIcon mUploadIcon;
  QIcon mDownloadIcon;
  QIcon mMountIcon;
  // icons made by setupActions() and used by later setup blocks
  QIcon mArrowDownIcon;
  QIcon mArrowUpIcon;
  QIcon mMount1Icon;
  QIcon mSortZAIcon;
  QIcon mSortAZIcon;
  QIcon mSortTimeZAIcon;
  QIcon mSortTimeAZIcon;
  QMessageBox *mQuittingErrorMsgBox = NULL;

#ifdef Q_OS_MACOS
  MacOsPowerSaving *mMacOsPowerSaving;
#endif

  // used for tasks transitions - prevent race conditions
  QMutex mMutex;
  QMutex mSaveQueueFileMutex;
  QMutex mSaveSchedulerFileMutex;
  QMutex mStopTaskMutex;
  QMutex mRunTaskMutex;
  QMutex mRunItemMutex;
  QMutex mJobsSortMutex;

  // if waiting for processes we show dialog - this is used to calculate delay
  int mQuitInfoDelay = 0;

  void addTasksToQueue();

  void restoreSchedulersFromFile();

  void sortJobs();
  void applyJobsFilter();
  bool mJobsTimeSortOrder = false;
  bool mJobsStatusSortOrder = false;
  QString mJobsSort = "byDate";
  QString mIconsLayout;
};
