#pragma once

#include "backend_features.h"
#include "item_model.h"
#include "pch.h"
#include "ui_remote_widget.h"

QString setRemoteMode(int, const QString &);

class IconCache;

class RemoteWidget : public QWidget {
  Q_OBJECT

public:
  RemoteWidget(IconCache *icons, const QString &remote,
               const QString &remoteType, QWidget *parent = nullptr);
  ~RemoteWidget();

  // hide or show the row of icons above the files list
  void setButtonsHidden(bool hidden);

signals:
  void addTransfer(const QString &message, const QString &source,
                   const QString &remote, const QStringList &args,
                   const QString &uniqueId, const QString &transferMode,
                   const QString &requestId);
  // fileName replaces "$file_name" in the player command (SplitStreamCommand)
  void addStream(const QString &remote, const QString &stream,
                 const QString &remoteType, const QString &fileName);
  void addNewMount(const QString &remote, const QString &folder,
                   const QString &remoteType, const QStringList &args,
                   const QString &script, const QString &uniqueId,
                   const QString &info);
  void addSavedTransfer(const QString &uniqueId, bool dryRun, bool addToQueue);
  // the rc listing found the rclone config locked (forwarded from the model)
  void configLocked();
  // "Serve..." on the folder `fs` ("remote:path")
  void serveRequested(const QString &fs);

private slots:

  void initialModelLoading();
  void preemptiveLoadingProcessor();

  void switchRemoteType();

  void processSelection(const QItemSelection &selected,
                        const QItemSelection &deselected);

  void refreshAfterMove();

  // Enter in the path field or Go: open the typed path as a root
  void goToEnteredPath();

private:
  Ui::RemoteWidget ui;
  bool mButtonToolsState = false;

  QString mRemoteType;
  // the remote name and whether its roots are drives (Windows local remote)
  QString mRemote;
  bool mIsLocal = false;

  ItemModel *model;
  // persistent: a header sort moves the roots, the default one is not row 0 then
  QPersistentModelIndex mRootIndex;

  // the last text the selection wrote into the path field; Esc restores it
  QString mPathText;
  // shows `text` in the path field unless the user is typing there
  void setPathText(const QString &text);
  // a typed root has files that still wait for their icon
  bool typedRootsWaitForIcons() const;

  // get include patterns from selection
  QStringList
  getSelectionFilteringPatterns(const QModelIndexList &multiSelection);

  // folders with already preloaded subfolders. The items, not the indexes:
  // sorting changes the row of an index, and the sets are searched for every
  // folder of the remote
  QSet<const Item *> mPreemptiveLoadingListDone;
  // folders already refreshed itself
  QSet<const Item *> mPreemptiveLoadingListDoneNodes;
  // queue of folders to refresh (preload)
  QModelIndexList mPreemptiveLoadingList;
  // queue of expanded folders still refreshing to refresh later all subfolders
  QModelIndexList mPreemptiveLoadingListPending;

  // mPreemptiveLoadingList deduplication status (run dedup when true)
  bool mPreemptiveLoadingListDups = true;
  // preemtive actions mutex
  QMutex preemptiveLoadingProcessorMutex;
  // preemptive loading on/off (true/false)
  bool mPreemptiveLoading = true;

  // Qtimer count for flashing info
  int mCount = 0;

  // Qtimer count for preeemptive loading level update
  int mCountLevel = 0;

  // how many rclone lsl/lsd processes for preeemptive loading
  int mMaxRcloneLsProcessCount = 10;

  // two indexes to refresh after move
  // persistent: they are read again while the source folder is listed
  QPersistentModelIndex mSrcIndex;
  QPersistentModelIndex mDestIndex;

  void clearPreemptiveQueues();
  // blanks the queued indexes in or under rows that are about to be removed
  // (their items are freed with the rows); the processor drops the blanks
  void forgetRemovedRows(const QModelIndex &parent, int first, int last);
  void dropForgottenIndexes();

  // actionServe: one folder selected and a daemon that runs or can be started
  void updateServeAction();
  QString mServeToolTip, mServeStatusTip;

  // what the backend can do (backend_features.h); every action stays on
  // until rclone answered, and when it could not
  std::optional<BackendFeatures> mFeatures;
  // Dedupe is offered: Google Drive, or a backend with duplicate names
  bool mCanDedupe = false;
  QMenu *mToolsMenu = nullptr;
  // turns off Public link, About and Cleanup when the backend has not got
  // them; run after every selection change has set the actions
  void applyBackendFeatures();
  void setBackendFeatures(const std::optional<BackendFeatures> &features);
};
