#include "remote_widget.h"
#include "check_dialog.h"
#include "dedupe_dialog.h"
#include "delete_progress_dialog.h"
#include "export_dialog.h"
#include "export_runner.h"
#include "global.h"
#include "icon_cache.h"
#include "item_model.h"
#include "list_of_job_options.h"
#include "mount_dialog.h"
#include "path_entry.h"
#include "progress_dialog.h"
#include "rclone_daemon.h"
#include "remote_folder_dialog.h"
#include "remote_actions.h"
#include "remote_ops.h"
#include "url_upload_dialog.h"
#include "transfer_dialog.h"
#include "rclone_process.h"
#include "utils.h"

namespace {

// A frameless scroll area around the row of tool buttons. The row keeps its
// natural width, but the window may be narrower than that: the rest of the row
// is reached by scrolling. Without it the minimum width of the main window
// follows the icon size of Preferences (1199 px at size 3, 1511 px at size 4,
// #156, #228). The vertical size is the row's, plus the scroll bar only while
// there is one.
class ButtonRowScroll : public QScrollArea {
public:
  explicit ButtonRowScroll(QWidget *parent) : QScrollArea(parent) {
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    // a click on a tool button must not move the keyboard focus from the file
    // tree to this area (QAbstractScrollArea is StrongFocus by default)
    setFocusPolicy(Qt::NoFocus);
    // the bar appears and goes away with the width of the row, not only with
    // the width of this area: follow the range
    connect(horizontalScrollBar(), &QScrollBar::rangeChanged, this,
            [this](int, int max) {
              const bool scrolls = max > 0;
              if (scrolls != mScrolls) {
                mScrolls = scrolls;
                updateGeometry();
              }
            });
  }

  QSize sizeHint() const override {
    QWidget *row = widget();
    if (!row) {
      return QScrollArea::sizeHint();
    }
    const QSize hint = row->sizeHint();
    return QSize(hint.width() + 2 * frameWidth(),
                 hint.height() + 2 * frameWidth() + scrollBarExtent());
  }

  QSize minimumSizeHint() const override {
    return QSize(QScrollArea::minimumSizeHint().width(), sizeHint().height());
  }

protected:
  // the row is hidden and shown by RemoteWidget::setButtonsHidden(): the area
  // around it follows; when the row's own layout changes (buttons hidden or
  // shown, another icon size or font) the area's height hint changes with it
  bool eventFilter(QObject *object, QEvent *event) override {
    if (object == widget()) {
      if (event->type() == QEvent::HideToParent) {
        hide();
      } else if (event->type() == QEvent::ShowToParent) {
        show();
      } else if (event->type() == QEvent::LayoutRequest) {
        updateGeometry();
      }
    }
    return QScrollArea::eventFilter(object, event);
  }

private:
  int scrollBarExtent() const {
    return mScrolls ? horizontalScrollBar()->sizeHint().height() : 0;
  }

  bool mScrolls = false;
};

// The item of an index: the same whatever the row the sorting gave it.
const Item *itemOf(const QModelIndex &index) {
  return static_cast<const Item *>(index.internalPointer());
}

} // namespace

RemoteWidget::RemoteWidget(IconCache *iconCache, const QString &remote,
                           const QString &remoteType, QWidget *parent)
    : QWidget(parent) {

  ui.setupUi(this);

  // the button row scrolls instead of widening the main window (#156, #228)
  {
    auto *scroll = new ButtonRowScroll(ui.layout);
    delete ui.verticalLayout->replaceWidget(ui.buttons, scroll);
    scroll->setWidget(ui.buttons);
    // QScrollArea fills the background of its widget and viewport; the row
    // stays transparent over the tab page like before
    ui.buttons->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
  }

  ui.frameTools->hide();
  ui.elidedMeasure->hide();

  bool isLocal = remoteType == "local";
  bool isGoogle = remoteType == "drive";
  mRemoteType = remoteType;

  QString root = isLocal ? "/" : QString();

  QString remoteMode = "main";
  //  QString remoteMode_ = "main";

  auto settings = GetSettings();

#ifndef Q_OS_WIN
  isLocal = false;
#endif
  mRemote = remote;
  mIsLocal = isLocal;

#ifdef Q_OS_WIN
  // as with Fusion style in Windows QTreeView font size does not scale
  // with QApplication::font() changes we control it manually using style sheet

  QFont defaultFont = QApplication::font();
  int fontSize = defaultFont.pointSize() + 3;

  QString fontStyleSheet =
      QString("QTreeView { font-size: %1px;}").arg(fontSize);
  ui.tree->setStyleSheet(fontStyleSheet);
#endif

  if (settings->value("Settings/preemptiveLoading").toBool()) {
    mPreemptiveLoading = true;
  } else {
    mPreemptiveLoading = false;
  }

  int preemptiveLoadingLevel =
      settings->value("Settings/preemptiveLoadingLevel").toInt();
  if (preemptiveLoadingLevel == 0) {
    mMaxRcloneLsProcessCount = 10;
  }
  if (preemptiveLoadingLevel == 1) {
    mMaxRcloneLsProcessCount = 20;
  }
  if (preemptiveLoadingLevel == 2) {
    mMaxRcloneLsProcessCount = 40;
  }

  QString buttonStyle = settings->value("Settings/buttonStyle").toString();
  QString buttonSize = settings->value("Settings/buttonSize").toString();
  QString iconsColour = settings->value("Settings/iconsColour").toString();
  settings->setValue("Settings/remoteMode", "main");
  ui.tree->setAlternatingRowColors(
      settings->value("Settings/rowColors", false).toBool());

  ui.cb_GoogleDriveMode->setDisabled(!isGoogle);
  // hide cb_GoogleDriveMode and Dedupe button for non Google remotes
  if (!isGoogle) {
    ui.cb_GoogleDriveMode->hide();
    ui.buttonDedupe->hide();
  }

  setButtonsHidden(settings->value("Settings/hideRemoteIcons", false).toBool());

  QString img_add = "";

  if (iconsColour == "white") {
    img_add = "_inv";
  }

  ui.refresh->setIcon(
      QIcon(":media/images/qbutton_icons/refresh" + img_add + ".png"));
  ui.mkdir->setIcon(
      QIcon(":media/images/qbutton_icons/mkdir" + img_add + ".png"));
  ui.rename->setIcon(
      QIcon(":media/images/qbutton_icons/rename" + img_add + ".png"));
  ui.move->setIcon(
      QIcon(":media/images/qbutton_icons/move" + img_add + ".png"));
  ui.copy->setIcon(
      QIcon(":media/images/qbutton_icons/copy" + img_add + ".png"));
  ui.purge->setIcon(
      QIcon(":media/images/qbutton_icons/purge" + img_add + ".png"));
  ui.actionNewMount->setIcon(
      QIcon(":media/images/qbutton_icons/mount" + img_add + ".png"));
  ui.stream->setIcon(
      QIcon(":media/images/qbutton_icons/stream" + img_add + ".png"));
  ui.upload->setIcon(
      QIcon(":media/images/qbutton_icons/upload" + img_add + ".png"));
  ui.download->setIcon(
      QIcon(":media/images/qbutton_icons/download" + img_add + ".png"));
  ui.actionCopyTo->setIcon(
      QIcon(":media/images/qbutton_icons/copy" + img_add + ".png"));
  ui.actionUploadFromUrl->setIcon(
      QIcon(":media/images/qbutton_icons/upload" + img_add + ".png"));
  ui.actionServe->setIcon(
      QIcon(":media/images/qbutton_icons/link" + img_add + ".png"));
  ui.actionCheck->setIcon(
      QIcon(":media/images/qbutton_icons/check" + img_add + ".png"));
  ui.getSize->setIcon(
      QIcon(":media/images/qbutton_icons/getsize" + img_add + ".png"));
  ui.getTree->setIcon(
      QIcon(":media/images/qbutton_icons/gettree" + img_add + ".png"));
  ui.link->setIcon(
      QIcon(":media/images/qbutton_icons/link" + img_add + ".png"));
  ui.export_->setIcon(
      QIcon(":media/images/qbutton_icons/export" + img_add + ".png"));
  ui.buttonTools->setIcon(
      QIcon(":media/images/qbutton_icons/tools" + img_add + ".png"));
  ui.getInfo->setIcon(
      QIcon(":media/images/qbutton_icons/info" + img_add + ".png"));
  ui.actionDedupe->setIcon(
      QIcon(":media/images/qbutton_icons/dedupe" + img_add + ".png"));
  ui.cleanup->setIcon(
      QIcon(":media/images/qbutton_icons/cleanup" + img_add + ".png"));

  ui.buttonRefresh->setDefaultAction(ui.refresh);
  ui.buttonMkdir->setDefaultAction(ui.mkdir);
  ui.buttonRename->setDefaultAction(ui.rename);
  ui.buttonCopy->setDefaultAction(ui.copy);
  ui.buttonMove->setDefaultAction(ui.move);
  ui.buttonPurge->setDefaultAction(ui.purge);
  ui.buttonMount->setDefaultAction(ui.actionNewMount);
  ui.buttonStream->setDefaultAction(ui.stream);
  ui.buttonServe->setDefaultAction(ui.actionServe);
  ui.buttonUpload->setDefaultAction(ui.upload);
  ui.buttonDownload->setDefaultAction(ui.download);
  ui.buttonCheck->setDefaultAction(ui.actionCheck);
  ui.buttonSize->setDefaultAction(ui.getSize);
  ui.buttonTree->setDefaultAction(ui.getTree);
  ui.buttonLink->setDefaultAction(ui.link);
  ui.buttonExport->setDefaultAction(ui.export_);
  ui.buttonInfo->setDefaultAction(ui.getInfo);

  // buttons and icons size
  int icon_w = 16;
  int icon_h = 16;
  if (buttonSize == "0") {
    icon_w = 24;
  }
  if (buttonSize == "1") {
    icon_w = 32;
  }
  if (buttonSize == "2") {
    icon_w = 48;
  }
  if (buttonSize == "3") {
    icon_w = 72;
  }
  if (buttonSize == "4") {
    icon_w = 96;
  }
  icon_h = icon_w;
  int button_width = 61;

  if (buttonStyle == "textandicon") {
    ui.buttonRefresh->setIconSize(QSize(icon_w, icon_h));
    ui.buttonMkdir->setIconSize(QSize(icon_w, icon_h));
    ui.buttonRename->setIconSize(QSize(icon_w, icon_h));
    ui.buttonMove->setIconSize(QSize(icon_w, icon_h));
    ui.buttonPurge->setIconSize(QSize(icon_w, icon_h));
    ui.buttonMount->setIconSize(QSize(icon_w, icon_h));
    ui.buttonStream->setIconSize(QSize(icon_w, icon_h));
    ui.buttonServe->setIconSize(QSize(icon_w, icon_h));
    ui.buttonUpload->setIconSize(QSize(icon_w, icon_h));
    ui.buttonDownload->setIconSize(QSize(icon_w, icon_h));
    ui.buttonSize->setIconSize(QSize(icon_w, icon_h));
    ui.buttonTree->setIconSize(QSize(icon_w, icon_h));
    ui.buttonLink->setIconSize(QSize(icon_w, icon_h));
    ui.buttonExport->setIconSize(QSize(icon_w, icon_h));
    ui.buttonCheck->setIconSize(QSize(icon_w, icon_h));

    ui.buttonRefresh->setMinimumWidth(button_width);
    ui.buttonMkdir->setMinimumWidth(button_width);
    ui.buttonRename->setMinimumWidth(button_width);
    ui.buttonMove->setMinimumWidth(button_width);
    ui.buttonPurge->setMinimumWidth(button_width);
    ui.buttonMount->setMinimumWidth(button_width);
    ui.buttonStream->setMinimumWidth(button_width);
    ui.buttonServe->setMinimumWidth(button_width);
    ui.buttonUpload->setMinimumWidth(button_width * 1.4);
    ui.buttonDownload->setMinimumWidth(button_width * 1.4);
    ui.buttonSize->setMinimumWidth(button_width);
    ui.buttonTree->setMinimumWidth(button_width);
    ui.buttonLink->setMinimumWidth(button_width);
    ui.buttonExport->setMinimumWidth(button_width);
    ui.buttonCheck->setMinimumWidth(button_width);

    ui.buttonInfo->setIconSize(QSize(icon_w, icon_h));
    ui.buttonInfo->setMinimumWidth(button_width);
    ui.buttonTools->setIconSize(QSize(icon_w, icon_h));
    ui.buttonTools->setMinimumWidth(button_width);
    ui.buttonDedupe->setIconSize(QSize(icon_w, icon_h));
    ui.buttonDedupe->setMinimumWidth(button_width);
    ui.buttonCopy->setIconSize(QSize(icon_w, icon_h));
    ui.buttonCopy->setMinimumWidth(button_width);

  } else {
    if (buttonStyle == "textonly") {

      ui.buttonRefresh->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonMkdir->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonRename->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonMove->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonPurge->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonMount->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonStream->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonServe->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonUpload->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonDownload->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonSize->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonTree->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonLink->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonExport->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonCheck->setToolButtonStyle(Qt::ToolButtonTextOnly);

      ui.buttonRefresh->setMinimumWidth(button_width);
      ui.buttonMkdir->setMinimumWidth(button_width);
      ui.buttonRename->setMinimumWidth(button_width);
      ui.buttonMove->setMinimumWidth(button_width);
      ui.buttonPurge->setMinimumWidth(button_width);
      ui.buttonMount->setMinimumWidth(button_width);
      ui.buttonStream->setMinimumWidth(button_width);
      ui.buttonServe->setMinimumWidth(button_width);
      ui.buttonUpload->setMinimumWidth(button_width * 1.4);
      ui.buttonDownload->setMinimumWidth(button_width * 1.4);
      ui.buttonSize->setMinimumWidth(button_width);
      ui.buttonTree->setMinimumWidth(button_width);
      ui.buttonLink->setMinimumWidth(button_width);
      ui.buttonExport->setMinimumWidth(button_width);
      ui.buttonCheck->setMinimumWidth(button_width);

      ui.buttonInfo->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonInfo->setMinimumWidth(button_width);
      ui.buttonTools->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonTools->setMinimumWidth(button_width);
      ui.buttonDedupe->setToolButtonStyle(Qt::ToolButtonTextOnly);
      ui.buttonDedupe->setMinimumWidth(button_width);
      ui.buttonCopy->setMinimumWidth(button_width);
      ui.buttonCopy->setToolButtonStyle(Qt::ToolButtonTextOnly);

    } else {
      // button style - icononly
      ui.buttonRefresh->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonRefresh->setIconSize(QSize(icon_w, icon_h));
      ui.buttonMkdir->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonMkdir->setIconSize(QSize(icon_w, icon_h));
      ui.buttonRename->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonRename->setIconSize(QSize(icon_w, icon_h));
      ui.buttonMove->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonMove->setIconSize(QSize(icon_w, icon_h));
      ui.buttonPurge->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonPurge->setIconSize(QSize(icon_w, icon_h));
      ui.buttonMount->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonMount->setIconSize(QSize(icon_w, icon_h));
      ui.buttonStream->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonServe->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonStream->setIconSize(QSize(icon_w, icon_h));
      ui.buttonServe->setIconSize(QSize(icon_w, icon_h));
      ui.buttonUpload->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonUpload->setIconSize(QSize(icon_w, icon_h));
      ui.buttonDownload->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonDownload->setIconSize(QSize(icon_w, icon_h));
      ui.buttonSize->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonSize->setIconSize(QSize(icon_w, icon_h));
      ui.buttonTree->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonTree->setIconSize(QSize(icon_w, icon_h));
      ui.buttonLink->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonLink->setIconSize(QSize(icon_w, icon_h));
      ui.buttonExport->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonExport->setIconSize(QSize(icon_w, icon_h));
      ui.buttonCheck->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonCheck->setIconSize(QSize(icon_w, icon_h));
      ui.buttonInfo->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonInfo->setIconSize(QSize(icon_w, icon_h));
      ui.buttonTools->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonTools->setIconSize(QSize(icon_w, icon_h));
      ui.buttonDedupe->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonDedupe->setIconSize(QSize(icon_w, icon_h));
      ui.buttonCopy->setToolButtonStyle(Qt::ToolButtonIconOnly);
      ui.buttonCopy->setIconSize(QSize(icon_w, icon_h));
    }
  }

  ui.refresh->setStatusTip("Refresh (F5)");
  ui.mkdir->setStatusTip("New Folder (F7) - rclone mkdir");
  ui.rename->setStatusTip("Rename (F2) - rclone moveto");
  ui.copy->setStatusTip("Server side copy - rclone copy");
  ui.move->setStatusTip("Server side move - rclone move");
  ui.purge->setStatusTip("Delete (Del) - rclone purge|delete");
  ui.actionNewMount->setStatusTip(
      "Mount remote to local filesystem - rclone mount");
  ui.stream->setStatusTip("Stream file - rclone cat | player -");
  ui.upload->setStatusTip("Upload files/directories (ALT-u)");
  ui.download->setStatusTip("Download files/directories (ALT-d)");
  ui.actionCopyTo->setStatusTip(
      "Copy the file to a chosen name or place - rclone copyto");
  ui.actionUploadFromUrl->setStatusTip(
      "Upload a file from a URL - rclone copyurl");
  ui.actionServe->setStatusTip(tr("Serve this folder - rclone serve"));
  mServeToolTip = ui.actionServe->toolTip();
  mServeStatusTip = ui.actionServe->statusTip();
  ui.getSize->setStatusTip("Get items size - rclone size");
  ui.getTree->setStatusTip("Show directory tree - rclone tree");
  ui.link->setStatusTip("Fetch public link - rclone link");
  ui.export_->setStatusTip("Export files' list");
  ui.actionCheck->setStatusTip(
      "Check remote's integrity - rclone check/cryptcheck");
  ui.actionDedupe->setStatusTip("Remove duplicated files - rclone dedupe");
  ui.getInfo->setStatusTip("Get remote info - rclone about");
  ui.actionTools->setStatusTip("Show additional tools");
  ui.cleanup->setStatusTip("Clean up the remote if possible. Empty the trash "
                           "or delete old file versions - rclone cleanup");

  QMenu *menuMode = new QMenu(this);
  menuMode->addAction(ui.getTree);
  menuMode->addAction(ui.link);
  menuMode->addAction(ui.actionCopyTo);
  menuMode->addAction(ui.actionUploadFromUrl);
  menuMode->addAction(ui.actionServe);
  menuMode->addAction(ui.export_);
  menuMode->addAction(ui.actionCheck);

  // more backends than Drive can hold duplicate names: setBackendFeatures
  // offers Dedupe for them once rclone said so
  mCanDedupe = remoteType == "drive";
  if (mCanDedupe) {
    menuMode->addAction(ui.actionDedupe);
  }
  menuMode->addAction(ui.cleanup);
  mToolsMenu = menuMode;
  // the tooltip says why Serve is disabled
  menuMode->setToolTipsVisible(true);
  ui.buttonTools->setMenu(menuMode);
  ui.buttonTools->setPopupMode(QToolButton::InstantPopup);

  // set combo box tooltips
  ui.cb_GoogleDriveMode->setItemData(0, "default", Qt::ToolTipRole);
  ui.cb_GoogleDriveMode->setItemData(1, "--drive-shared-with-me",
                                     Qt::ToolTipRole);
  ui.cb_GoogleDriveMode->setItemData(2, "--drive-trashed-only",
                                     Qt::ToolTipRole);

  ui.tree->sortByColumn(0, Qt::AscendingOrder);
  ui.tree->header()->setSectionsMovable(false);

  model = new ItemModel(iconCache, remote, this);
  QObject::connect(model, &ItemModel::configLocked, this,
                   &RemoteWidget::configLocked);
  // the preemptive loading queues hold plain indexes: one whose folder goes
  // away (a refresh that no longer lists it, a delete, a closed root) must
  // not be used after its item is freed
  QObject::connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this,
                   &RemoteWidget::forgetRemovedRows);
  ui.tree->setModel(model);
  // the Tier column (storage class) only for remotes that have one
  ui.tree->hideColumn(3);
  QObject::connect(model, &ItemModel::tierSeen, this, [this]() {
    ui.tree->showColumn(3);
    ui.tree->resizeColumnToContents(3);
  });
  QTimer::singleShot(0, ui.tree, SLOT(setFocus()));

  // the drives of the Windows local "remote" are no rclone remote to ask
  if (!mIsLocal) {
    queryBackendFeatures(remote, this,
                         [this](const std::optional<BackendFeatures> &f) {
                           setBackendFeatures(f);
                         });
  }

  connect(ui.tree->selectionModel(),
          SIGNAL(selectionChanged(QItemSelection, QItemSelection)),
          SLOT(processSelection(QItemSelection, QItemSelection)));

  QObject::connect(model, &QAbstractItemModel::layoutChanged, this, [=]() {
    ui.tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui.tree->resizeColumnToContents(1);
    ui.tree->resizeColumnToContents(2);
    if (!ui.tree->isColumnHidden(3)) {
      ui.tree->resizeColumnToContents(3);
    }
  });

  QObject::connect(ui.tree, &QAbstractItemView::clicked, this, [=]() {
    // not used now

    //    QModelIndex index;
    //    QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
    //    index = selection.at(0);

    //    qDebug() << "index: " << index;
  });

  QObject::connect(
      ui.tree, &QTreeView::expanded, this, [=](const QModelIndex &index) {
        if (!mPreemptiveLoading) {
          return;
        }

        // preemptive loading
        QMutexLocker locker(&preemptiveLoadingProcessorMutex);

        mPreemptiveLoadingListDoneNodes.insert(itemOf(index));

        if (!mPreemptiveLoadingListDone.contains(itemOf(index))) {

          if (model->isLoading(model->index(0, 0, index))) {
            mPreemptiveLoadingListPending.append(index);
            mPreemptiveLoadingListDone.insert(itemOf(index));
          } else {
            mPreemptiveLoadingListDone.insert(itemOf(index));
            // preload children
            for (int i = 0; i < model->rowCount(index); ++i) {
              if (model->isFolder(model->index(i, 0, index))) {
                mPreemptiveLoadingList.append(model->index(i, 0, index));
                mPreemptiveLoadingListDups = true;
              }
            }
          }
        }

        /*
              QModelIndex parentIndex = index.parent();
                if (!mPreemptiveLoadingListDone.contains(parentIndex)) {
                  // preload peers
                  for (int i = 0; i < model->rowCount(parentIndex); ++i) {
                    if (model->isFolder(model->index(i, 0, parentIndex))) {
                      mPreemptiveLoadingList.append(model->index(i, 0,
           parentIndex)); mPreemptiveLoadingListDups = true;
                    }
                  }
                  mPreemptiveLoadingListDone.append(parentIndex);
                }
        */

        QTimer::singleShot(0, this, SLOT(preemptiveLoadingProcessor()));
      });

  QObject::connect(
      ui.tree->selectionModel(), &QItemSelectionModel::selectionChanged, this,
      [=]() {
        QModelIndex index;
        QModelIndexList selection = ui.tree->selectionModel()->selectedRows();

        int multiSelectCount = selection.count();

        if (selection.isEmpty()) {
          for (auto child : findChildren<QAction *>()) {
            child->setDisabled(true);
          }
          ui.getInfo->setDisabled(false);
          ui.cleanup->setDisabled(false);
          updateServeAction();
          applyBackendFeatures();
          // Ctrl+L must work without a selection
          ui.actionGoToPath->setDisabled(false);
          setPathText(QString());
          return;
        }

        if (multiSelectCount > 1) {
          for (auto child : findChildren<QAction *>()) {
            child->setDisabled(true);
          }
          ui.refresh->setDisabled(false);
          ui.purge->setDisabled(false);
          ui.copy->setDisabled(false);
          ui.move->setDisabled(false);
          ui.download->setDisabled(false);
          ui.getSize->setDisabled(false);
          ui.getInfo->setDisabled(false);

          // the loading / listing error rows are not files: no action may
          // use them (refresh only reloads their parent folder)
          for (const QModelIndex &selected : selection) {
            if (model->isSpecial(selected)) {
              ui.purge->setDisabled(true);
              ui.copy->setDisabled(true);
              ui.move->setDisabled(true);
              ui.download->setDisabled(true);
              ui.getSize->setDisabled(true);
              break;
            }
          }

          // a top-level row is the root of the tab (the remote's default
          // folder, a typed path or a drive): Delete would purge all of it.
          // The same rule as for one selected row.
          for (const QModelIndex &selected : selection) {
            if (model->isTopLevel(selected)) {
              ui.purge->setDisabled(true);
              ui.copy->setDisabled(true);
              ui.move->setDisabled(true);
              break;
            }
          }

          updateServeAction();
          applyBackendFeatures();
          ui.actionGoToPath->setDisabled(false);
          setPathText(QString());
          return;
        }

        // there is only once item selected
        index = selection.at(0);

        bool topLevel = model->isTopLevel(index);
        bool isFolder = model->isFolder(index);
        bool driveModeButtons = false;
        bool isNotMountable = false;
        QDir path;

        if (remoteType == "drive") {
          // for Google Drive --drive-shared-with-me and --drive-trashed-only is
          // read only
          driveModeButtons = (ui.cb_GoogleDriveMode->currentIndex() == 1 ||
                              ui.cb_GoogleDriveMode->currentIndex() == 2);
        }

// mount is not supported by rclone on these systems
#if defined(Q_OS_OPENBSD) || defined(Q_OS_NETBSD)
        isNotMountable = true;
#endif

        // local file system is not mountable
        if (remoteType == "local") {
          isNotMountable = true;
        }

        // the loading spinner and the listing error row (Item::Special) are
        // no file or folder: every action is off, except refresh on the error
        // row (it reloads the parent folder = retry)
        if (model->isLoading(index) || model->isSpecial(index)) {
          ui.refresh->setDisabled(model->isLoading(index));

          ui.mkdir->setDisabled(true);
          ui.copy->setDisabled(true);
          ui.move->setDisabled(true);
          ui.rename->setDisabled(true);
          ui.purge->setDisabled(true);

          ui.actionNewMount->setDisabled(true);
          ui.stream->setDisabled(true);
          ui.upload->setDisabled(true);
          ui.download->setDisabled(true);
          ui.actionCopyTo->setDisabled(true);
          ui.actionUploadFromUrl->setDisabled(true);
          ui.actionServe->setDisabled(true);

          ui.getSize->setDisabled(true);

          ui.getTree->setDisabled(true);
          ui.link->setDisabled(true);
          ui.export_->setDisabled(true);
          ui.actionCheck->setDisabled(true);
          ui.actionDedupe->setDisabled(true);

          ui.getInfo->setDisabled(false);
          ui.cleanup->setDisabled(false);

          ui.cb_GoogleDriveMode->setDisabled(true);
          path = model->path(model->parent(index));

        } else {

          ui.refresh->setDisabled(false);

          ui.mkdir->setDisabled(driveModeButtons);
          ui.rename->setDisabled(topLevel || driveModeButtons);
          ui.copy->setDisabled(topLevel || driveModeButtons);
          ui.move->setDisabled(topLevel || driveModeButtons);
          ui.purge->setDisabled(topLevel || driveModeButtons);

          ui.actionNewMount->setDisabled(!isFolder || isNotMountable);
          ui.stream->setDisabled(isFolder);
          ui.upload->setDisabled(!isFolder || driveModeButtons);
          ui.download->setDisabled(false);
          ui.actionCopyTo->setDisabled(isFolder || topLevel || driveModeButtons);
          ui.actionUploadFromUrl->setDisabled(!isFolder || driveModeButtons);

          ui.getSize->setDisabled(false);
          ui.getTree->setDisabled(!isFolder);
          ui.link->setDisabled(topLevel);
          ui.export_->setDisabled(!isFolder);
          ui.actionCheck->setDisabled(!isFolder);
          ui.actionDedupe->setDisabled(!isFolder || driveModeButtons);

          ui.getInfo->setDisabled(false);
          ui.cleanup->setDisabled(false);

          ui.cb_GoogleDriveMode->setDisabled(!isGoogle);

          path = model->path(index);
        }

        updateServeAction();
        applyBackendFeatures();
        ui.actionGoToPath->setDisabled(false);

        setPathText(
            remote + ":" +
            (isLocal ? QDir::toNativeSeparators(path.path()) : path.path()));
      });

  // Serve needs the daemon: follow its state (global.daemon is null without
  // one; the receiver is this, so the connection goes with the tab)
  if (global.daemon) {
    QObject::connect(global.daemon, &RcloneDaemon::stateChanged, this,
                     [this]() { updateServeAction(); });
  }
  updateServeAction();

  // QObject::connect(ui.refresh
  QObject::connect(ui.refresh, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndexList multiSelection = ui.tree->selectionModel()->selectedRows();
    int multiSelectCount = multiSelection.count();

    if (multiSelectCount < 2) {
      QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
      model->refresh(index);
    } else {

      bool parentRefreshed = false;
      for (int i = 0; i < multiSelectCount; ++i) {
        QModelIndex multiIndex = multiSelection.at(i);
        if (model->isFolder(multiIndex)) {
          model->refresh(multiIndex);
        } else {
          // refresh parent folder only once
          if (!parentRefreshed) {
            model->refresh(multiIndex);
            parentRefreshed = true;
          };
        }
      }
    }
  });

  // QObject::connect(ui.mkdir
  QObject::connect(ui.mkdir, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    if (!model->isFolder(index)) {
      index = index.parent();
    }
    QDir path = model->path(index);
    QString pathMsg =
        isLocal ? QDir::toNativeSeparators(path.path()) : path.path();

    if (pathMsg.isEmpty()) {
      pathMsg = metrix.elidedText(remote, Qt::ElideMiddle, 500) + ":";
    }

    // the dialog asks for the name of the new folder; the parent is only in
    // the title, and OK stays disabled for a name rclone cannot create
    QDialog nameDialog(this);
    nameDialog.setWindowTitle(
        tr("Create folder in '%1'")
            .arg(metrix.elidedText(pathMsg, Qt::ElideMiddle, 500)));
    nameDialog.setMinimumWidth(400);
    QVBoxLayout *nameLayout = new QVBoxLayout(&nameDialog);
    QLineEdit *nameEdit = new QLineEdit(&nameDialog);
    QLabel *nameLabel = new QLabel(tr("Folder name:"), &nameDialog);
    nameLabel->setBuddy(nameEdit);
    QDialogButtonBox *nameButtons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &nameDialog);
    nameLayout->addWidget(nameLabel);
    nameLayout->addWidget(nameEdit);
    nameLayout->addWidget(nameButtons);
    QPushButton *okButton = nameButtons->button(QDialogButtonBox::Ok);
    okButton->setEnabled(false);
    QObject::connect(nameEdit, &QLineEdit::textChanged, &nameDialog,
                     [=](const QString &text) {
                       okButton->setEnabled(
                           RemoteOps::isValidFolderName(text));
                     });
    QObject::connect(nameButtons, &QDialogButtonBox::accepted, &nameDialog,
                     &QDialog::accept);
    QObject::connect(nameButtons, &QDialogButtonBox::rejected, &nameDialog,
                     &QDialog::reject);

    if (nameDialog.exec() != QDialog::Accepted) {
      return;
    }
    const QString name = nameEdit->text();
    if (!RemoteOps::isValidFolderName(name)) {
      return;
    }

    QString folder = RemoteOps::joinPath(path.path(), name);

    QString folderMsg = metrix.elidedText(
        (isLocal ? QDir::toNativeSeparators(folder) : folder),
        Qt::ElideMiddle, 500);

    const QStringList common =
        GetRcloneConf() + GetRemoteModeRcloneOptions() +
        GetDefaultOptionsList("defaultRcloneOptions");

    QProcess process;
    ApplyRcloneEnvironment(&process);
    process.setProgram(GetRclone());
    process.setArguments(
        RemoteOps::mkdirArgs(remote, path.path(), name, common));
    process.setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog progress("New Folder", "Creating...",
                            "\"" + folderMsg + "\"", &process, this);
    // without this the dialog's Cancel button stays disabled while a
    // hanging mkdir runs
    progress.allowToClose();

    // a mkdir that does not answer is killed after the timeout (the timer
    // goes away with the process, which outlives it)
    bool timedOut = false;
    QTimer::singleShot(RemoteOps::kMkdirTimeoutMs, &process, [&]() {
      if (process.state() != QProcess::NotRunning) {
        timedOut = true;
        process.kill();
        progress.reject();
      }
    });

    // a listing that ends while the dialog is open can take the folder out of
    // the tree: a persistent index notices, a plain one would dangle
    const QPersistentModelIndex folderIndex(index);
    const bool created = progress.exec() == QDialog::Accepted;
    if (timedOut) {
      process.waitForFinished(3000);
      QMessageBox::critical(
          this, tr("Create folder"),
          tr("The operation timed out after %1 seconds and was cancelled.")
              .arg(RemoteOps::kMkdirTimeoutMs / 1000));
    } else if (created && folderIndex.isValid()) {
      model->refresh(folderIndex);
    }
  });

  // QObject::connect(ui.rename
  QObject::connect(ui.rename, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path = model->path(index).path();
    QString pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;

    const QString oldName = model->data(index, Qt::DisplayRole).toString();
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, "Rename",
        QString("New name for %1")
            .arg("\"" + metrix.elidedText(pathMsg, Qt::ElideMiddle, 500) +
                 "\""),
        QLineEdit::Normal, oldName, &ok);
    if (!ok || name == oldName) {
      return;
    }
    // a name with '/' would move the item into another folder
    if (!RemoteOps::isValidFolderName(name)) {
      QMessageBox::warning(this, tr("Rename"),
                           tr("\"%1\" is not a valid name.").arg(name));
      return;
    }

    const bool isFolder = model->isFolder(index);
    const QString dest = model->path(index.parent()).filePath(name);
    const QStringList common =
        GetRcloneConf() + GetRemoteModeRcloneOptions() +
        GetDefaultOptionsList("defaultRcloneOptions");

    QProcess process;
    ApplyRcloneEnvironment(&process);
    process.setProgram(GetRclone());
    process.setArguments(
        RemoteOps::renameArgs(remote, path, dest, isFolder, common));
    process.setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog progress(
        "Rename", "Renaming...",
        "\"" + metrix.elidedText(pathMsg, Qt::ElideMiddle, 500) + "\"",
        &process, this);
    // without this the dialog's Cancel button stays disabled while a
    // hanging rename runs
    progress.allowToClose();
    // a listing that ends while the dialog is open can take the item out of
    // the tree: a persistent index notices, a plain one would dangle
    const QPersistentModelIndex renamedIndex(index);
    const bool renamed = progress.exec() == QDialog::Accepted;

    // An empty folder of a bucket based remote is only a marker object, which
    // rclone move does not carry over: create the new folder and remove the
    // old one. Both fail harmlessly where the move already did the job.
    if (isFolder) {
      process.waitForFinished(3000);
      const QList<QStringList> followUps = RemoteOps::folderRenameFollowUps(
          remote, mRemoteType, path, dest, process.state(), process.error(),
          process.exitStatus(), process.exitCode(), common);
      if (!followUps.isEmpty()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (const QStringList &args : followUps) {
          QProcess step;
          ApplyRcloneEnvironment(&step);
          step.setProgram(GetRclone());
          step.setArguments(args);
          step.setProcessChannelMode(QProcess::MergedChannels);
          step.start(QIODevice::ReadOnly);
          if (!step.waitForFinished(20000)) {
            step.kill();
            step.waitForFinished(2000);
          }
        }
        QApplication::restoreOverrideCursor();
      }
    }

    if (renamed && renamedIndex.isValid()) {
      model->rename(renamedIndex, name);
    }
  });

  //!!! QObject::connect(ui.copy
  QObject::connect(ui.copy, &QAction::triggered, this, [=]() {
    QString rMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QString progressMsg;
    QModelIndexList multiSelection = ui.tree->selectionModel()->selectedRows();
    int multiSelectCount = multiSelection.count();
    bool isMultiSelect = (multiSelection.count() > 1);
    bool isMove = false; // copy operation

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    if (multiSelectCount == 0) {
      return;
    }

    QStringList filterList;
    QStringList filterListFinal;
    QStringList args;

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
    QModelIndex sourceIndex;
    QModelIndex sourceRefreshIndex;
    QModelIndex destIndex;
    QString path = model->path(index).path();

    QString pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;
    QString destFolder = model->path(index.parent()).path() + "/";
    QString toolTip;

    if (isMultiSelect) {
      sourceIndex = index.parent();
      sourceRefreshIndex = sourceIndex;
      path = model->path(index.parent()).path();

      // get sselection patterns for --filter
      QStringList tmpList;
      tmpList = getSelectionFilteringPatterns(multiSelection);

      for (int i = 0; i < tmpList.count(); ++i) {
        QString tmp = tmpList.at(i);
        tmp = "+ " + tmp;
        filterList << tmp;
      }

      filterList << "- *";

    } else {
      sourceIndex = index;

      if (model->isTopLevel(sourceIndex)) {
        sourceRefreshIndex = sourceIndex;
      } else {
        sourceRefreshIndex = sourceIndex.parent();
      }
    }

    RemoteFolderDialog rfd(isMove, isMultiSelect, filterList, sourceIndex,
                           remote, mRemoteType, rMode, isLocal, mRootIndex,
                           model, this);

    if (rfd.exec() == QDialog::Accepted) {

      destIndex = rfd.pDestIndex;

      args << rfd.getOptions();

      filterListFinal << rfd.getFilterList();

      // as we run rclone directly here we have to add --filter
      for (int i = 0; i < filterListFinal.count(); ++i) {
        args << "--filter";
        args << filterListFinal.at(i);
      }

      if (isMultiSelect) {

        destFolder = model->path(rfd.pDestIndex).path();
        toolTip = QString("%1 items from \"%2\" to \"%3:%4\"")
                      .arg(multiSelectCount)
                      .arg(path)
                      .arg(remote)
                      .arg(destFolder);

        pathMsg = QString("%1 items from \"%2\" to \"%3:%4\"")
                      .arg(multiSelectCount)
                      .arg(metrix.elidedText(path, Qt::ElideMiddle, 250))
                      .arg(metrix.elidedText(remote, Qt::ElideMiddle, 150))
                      .arg(metrix.elidedText(destFolder, Qt::ElideMiddle, 250));

      } else {

        if (model->isFolder(sourceIndex)) {
          // folder
          destFolder = (model->path(rfd.pDestIndex))
                           .filePath((model->path(sourceIndex)).dirName());
          sourceIndex = sourceIndex.parent();

        } else {
          // file
          destFolder = model->path(rfd.pDestIndex).path();
        }
        toolTip = QString("\"%1\" to \"%2:%3\"")
                      .arg(path)
                      .arg(remote)
                      .arg(destFolder);

        pathMsg = QString("\"%1\" to \"%2:%3\"")
                      .arg(metrix.elidedText(path, Qt::ElideMiddle, 250))
                      .arg(metrix.elidedText(remote, Qt::ElideMiddle, 150))
                      .arg(metrix.elidedText(destFolder, Qt::ElideMiddle, 250));
      }

    } else {

      return;
    }

    QProcess process;
    ApplyRcloneEnvironment(&process);
    process.setProgram(GetRclone());
    process.setArguments(QStringList()
                         << "copy" << GetRcloneConf()
                         << GetRemoteModeRcloneOptions()
                         << GetDefaultOptionsList("defaultRcloneOptions")
                         << RemoteOps::emptyDirMarkerFlags(args)
                         << remote + ":" + path << remote + ":" + destFolder
                         << args);

    process.setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog progress(
        "Copy", "Copying... ", pathMsg, &process, this,
        !(args.contains("--dry-run") || args.contains("--verbose")), false,
        toolTip);

    if (args.contains("--dry-run") || args.contains("--verbose")) {
      progress.expand();
    }
    progress.allowToClose();

    // the destination may leave the tree while the copy runs
    const QPersistentModelIndex destToRefresh(destIndex);
    progress.exec();

    // Refresh
    if (destToRefresh.isValid()) {
      model->refresh(destToRefresh);
    }
  });

  //!!! QObject::connect(ui.move
  QObject::connect(ui.move, &QAction::triggered, this, [=]() {
    QString rMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QString progressMsg;
    QModelIndexList multiSelection = ui.tree->selectionModel()->selectedRows();
    int multiSelectCount = multiSelection.count();
    bool isMultiSelect = (multiSelection.count() > 1);
    bool isMove = true;

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    if (multiSelectCount == 0) {
      return;
    }

    QStringList filterList;
    QStringList filterListFinal;
    QStringList args;

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
    QModelIndex sourceIndex;
    QModelIndex sourceRefreshIndex;
    QModelIndex destIndex;
    QString path = model->path(index).path();

    QString pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;
    QString destFolder = model->path(index.parent()).path() + "/";
    QString toolTip;

    if (isMultiSelect) {
      sourceIndex = index.parent();
      sourceRefreshIndex = sourceIndex;
      path = model->path(index.parent()).path();

      // get sselection patterns for --filter
      QStringList tmpList;
      tmpList = getSelectionFilteringPatterns(multiSelection);

      for (int i = 0; i < tmpList.count(); ++i) {
        QString tmp = tmpList.at(i);
        tmp = "+ " + tmp;
        filterList << tmp;
      }

      filterList << "- *";

    } else {
      sourceIndex = index;

      if (model->isTopLevel(sourceIndex)) {
        sourceRefreshIndex = sourceIndex;
      } else {
        sourceRefreshIndex = sourceIndex.parent();
      }
    }

    RemoteFolderDialog rfd(isMove, isMultiSelect, filterList, sourceIndex,
                           remote, mRemoteType, rMode, isLocal, mRootIndex,
                           model, this);

    if (rfd.exec() == QDialog::Accepted) {

      destIndex = rfd.pDestIndex;

      args << rfd.getOptions();

      filterListFinal << rfd.getFilterList();

      // as we run rclone directly here we have to add --filter
      for (int i = 0; i < filterListFinal.count(); ++i) {
        args << "--filter";
        args << filterListFinal.at(i);
      }

      if (isMultiSelect) {

        destFolder = model->path(rfd.pDestIndex).path();
        toolTip = QString("%1 items from \"%2\" to \"%3:%4\"")
                      .arg(multiSelectCount)
                      .arg(path)
                      .arg(remote)
                      .arg(destFolder);

        pathMsg = QString("%1 items from \"%2\" to \"%3:%4\"")
                      .arg(multiSelectCount)
                      .arg(metrix.elidedText(path, Qt::ElideMiddle, 250))
                      .arg(metrix.elidedText(remote, Qt::ElideMiddle, 150))
                      .arg(metrix.elidedText(destFolder, Qt::ElideMiddle, 250));

      } else {

        if (model->isFolder(sourceIndex)) {
          // folder
          destFolder = (model->path(rfd.pDestIndex))
                           .filePath((model->path(sourceIndex)).dirName());
          sourceIndex = sourceIndex.parent();

        } else {
          // file
          destFolder = model->path(rfd.pDestIndex).path();
        }
        toolTip = QString("\"%1\" to \"%2:%3\"")
                      .arg(path)
                      .arg(remote)
                      .arg(destFolder);

        pathMsg = QString("\"%1\" to \"%2:%3\"")
                      .arg(metrix.elidedText(path, Qt::ElideMiddle, 250))
                      .arg(metrix.elidedText(remote, Qt::ElideMiddle, 150))
                      .arg(metrix.elidedText(destFolder, Qt::ElideMiddle, 250));
      }

    } else {

      return;
    }

    const QStringList common =
        GetRcloneConf() + GetRemoteModeRcloneOptions() +
        GetDefaultOptionsList("defaultRcloneOptions");
    // a single folder moves as a whole into the chosen location (L/F); a
    // file, or the selection of several items, keeps its destination
    const bool isFolderMove = !isMultiSelect && model->isFolder(index);
    // the folder is already in the chosen location: rclone would do nothing
    // (and the cleanup below must not remove it), so there is nothing to run
    if (isFolderMove &&
        RemoteOps::isSameLocation(
            path, RemoteOps::folderMoveDest(
                      path, model->path(destIndex).path()))) {
      return;
    }

    QProcess process;
    ApplyRcloneEnvironment(&process);
    process.setProgram(GetRclone());
    process.setArguments(
        isFolderMove ? RemoteOps::folderMoveArgs(
                           remote, path, model->path(destIndex).path(), common,
                           args)
                     : RemoteOps::moveArgs(remote, path, destFolder, common,
                                           args));

    process.setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog progress(
        "Move", "Moving... ", pathMsg, &process, this,
        !(args.contains("--dry-run") || args.contains("--verbose")), false,
        toolTip);

    if (args.contains("--dry-run") || args.contains("--verbose")) {
      progress.expand();
    }
    progress.allowToClose();

    // the folders to refresh may leave the tree while the move runs
    const QPersistentModelIndex sourceToRefresh(sourceRefreshIndex);
    const QPersistentModelIndex destToRefresh(destIndex);
    const QString destPath = model->path(destIndex).path();
    progress.exec();

    // When the destination folder exists, or the backend cannot move a
    // directory server side, rclone moves the files one by one and leaves the
    // emptied source folder behind (upstream #171): remove it. rmdir fails
    // harmlessly on a folder that is gone or not empty; the exit code of the
    // move, not the dialog result, tells whether it succeeded.
    if (isFolderMove) {
      process.waitForFinished(3000);
    }
    if (RemoteOps::shouldCleanSource(
            isFolderMove, mRemoteType, path,
            RemoteOps::folderMoveDest(path, destPath),
            process.state(), process.error(), process.exitStatus(),
            process.exitCode(), args)) {
      QApplication::setOverrideCursor(Qt::WaitCursor);
      QProcess cleanup;
      ApplyRcloneEnvironment(&cleanup);
      cleanup.setProgram(GetRclone());
      cleanup.setArguments(RemoteOps::sourceCleanupArgs(remote, path, common));
      cleanup.setProcessChannelMode(QProcess::MergedChannels);
      cleanup.start(QIODevice::ReadOnly);
      if (!cleanup.waitForFinished(20000)) {
        cleanup.kill();
        cleanup.waitForFinished(2000);
      }
      QApplication::restoreOverrideCursor();
    }

    // Refresh
    if (sourceToRefresh.isValid()) {
      model->refresh(sourceToRefresh);
    }
    mSrcIndex = sourceToRefresh;
    mDestIndex = destToRefresh;

    // refresh folders one by one
    QTimer::singleShot(500, Qt::CoarseTimer, this, SLOT(refreshAfterMove()));

    clearPreemptiveQueues();
  });

  //!!! QObject::connect(ui.purge
  QObject::connect(ui.purge, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
    QModelIndex index;

    int button = QMessageBox::question(
        this, "Delete",
        QString("Are you sure you want to delete %1 selected item(s)?")
            .arg(selection.count()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (button == QMessageBox::Yes) {

      // list of rclone args for delete operations
      QList<QStringList> pDataList;
      // every folder an item is deleted from (a selection can span several
      // expanded folders; only the last one used to be refreshed)
      QList<QPersistentModelIndex> parents;

      for (int i = 0; i < selection.count(); i++) {

        index = selection.at(i);
        const QPersistentModelIndex parent(index.parent());
        if (!parents.contains(parent)) {
          parents.append(parent);
        }

        QString path = model->path(index).path();
        QString pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;

        pDataList.append(RemoteOps::deleteArgs(
            remote, path, model->isFolder(index),
            GetRcloneConf() + GetRemoteModeRcloneOptions() +
                GetDefaultOptionsList("defaultRcloneOptions")));
      }

      DeleteProgressDialog deleteProgress(pDataList, this, true);
      deleteProgress.allowToClose();
      deleteProgress.exec();
      for (const QPersistentModelIndex &parent : parents) {
        // a top-level row has no parent row (and cannot be deleted)
        if (parent.isValid()) {
          model->refresh(parent);
        }
      }
      clearPreemptiveQueues();
    } // yes button
  });

  // QObject::connect(ui.stream,
  QObject::connect(ui.stream, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
    QString path = model->path(index).path();

    auto settings = GetSettings();
    bool streamConfirmed =
        settings->value("Settings/streamConfirmed", false).toBool();
    QString stream = settings->value("Settings/stream", "vlc -").toString();
    if (!streamConfirmed) {
      QString result = QInputDialog::getText(
          this, "Stream",
          "Enter stream command (file will be passed in STDIN):",
          QLineEdit::Normal, stream);
      if (result.isEmpty()) {
        return;
      }

      stream = result;

      settings->setValue("Settings/stream", stream);
      settings->setValue("Settings/streamConfirmed", true);
    }

    // several players separated by '|' (e.g. "mpv - | vlc - | mplayer -"):
    // let the user pick one, a single command is used directly
    const QStringList choices =
        stream.split('|', Qt::SkipEmptyParts);
    if (choices.size() > 1) {
      QDialog chooser(this);
      chooser.setWindowTitle("Player?");
      auto layout = new QVBoxLayout(&chooser);
      layout->addWidget(new QLabel("Play with:"));
      auto list = new QListWidget();
      QStringList commands;
      for (const QString &choice : choices) {
        QString cmd = choice.trimmed();
        if (cmd.isEmpty()) {
          continue;
        }
        QString exe = cmd.section(' ', 0, 0).remove('"');
        if (cmd.startsWith('"')) {
          exe = cmd.section('"', 1, 1);
        }
        list->addItem(QFileInfo(exe).fileName());
        commands << cmd;
      }
      list->setCurrentRow(0);
      layout->addWidget(list);
      auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                          QDialogButtonBox::Cancel);
      layout->addWidget(buttons);
      QObject::connect(buttons, &QDialogButtonBox::accepted, &chooser,
                       &QDialog::accept);
      QObject::connect(buttons, &QDialogButtonBox::rejected, &chooser,
                       &QDialog::reject);
      QObject::connect(list, &QListWidget::itemDoubleClicked, &chooser,
                       &QDialog::accept);
      chooser.resize(220, 200);
      if (chooser.exec() != QDialog::Accepted || list->currentRow() < 0) {
        return;
      }
      stream = commands.at(list->currentRow());
    }

    // "$file_name" is replaced in each argument of the split command, so a
    // name with spaces stays one argument
    emit addStream(remote + ":" + path, stream, remoteType,
                   QFileInfo(path).fileName());
  });

  // QObject::connect(ui.link
  QObject::connect(ui.link, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    QString toolTip;

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path = model->path(index).path();

    QString pathMsg =
        metrix.elidedText((isLocal ? QDir::toNativeSeparators(path) : path),
                          Qt::ElideMiddle, 500);

    toolTip = "\"" + remote + ":" +
              (isLocal ? QDir::toNativeSeparators(path) : path) + "\"";

    QProcess *process = new QProcess;
    ApplyRcloneEnvironment(process);
    process->setProgram(GetRclone());
    process->setArguments(QStringList()
                          << "link" << GetRcloneConf()
                          << GetRemoteModeRcloneOptions()
                          << GetDefaultOptionsList("defaultRcloneOptions")
                          << remote + ":" + path);
    process->setProcessChannelMode(QProcess::MergedChannels);
    ProgressDialog *progress =
        new ProgressDialog("Fetch Public Link", "Running... ",
                           QString("Public link for: ") + "\"" +
                               metrix.elidedText(remote, Qt::ElideMiddle, 150) +
                               ":" + pathMsg + "\"",
                           process, NULL, false, true, toolTip);
    progress->expand();
    progress->allowToClose();
    progress->deleteWhenClosed(process);
    progress->show();
  });

  //!!! QObject::connect(ui.upload
  QObject::connect(ui.upload, &QAction::triggered, this, [=]() {
    QString _remoteMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    if (!model->isFolder(index)) {
      index = index.parent();
    }
    QDir path = model->path(index);

    QStringList empty;
    TransferDialog t(false, false, remote, path, true, remoteType, _remoteMode,
                     false, empty, this);
    if (t.exec() == QDialog::Accepted) {

      if (t.getDryRun() || t.getTaskId() == "") {

        QString src = t.getSource();
        QString dst = t.getDest();
        QStringList args = t.getOptions();
        QString info;

        if (t.getDryRun()) {
          args << "--dry-run";
          info = QString("Dry run, %1 from %2").arg(t.getMode()).arg(src);
        } else {
          info = QString("%1 from %2").arg(t.getMode()).arg(src);
        }
        emit addTransfer(info, src, dst, args, QUuid::createUuid().toString(),
                         "", QUuid::createUuid().toString());

      } else {
        emit addSavedTransfer(t.getTaskId(), t.getDryRun(), t.getAddToQueue());
      }
    }
  });

  //!!! QObject::connect(ui.download
  QObject::connect(ui.download, &QAction::triggered, this, [=]() {
    QString _remoteMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
    QDir path = model->path(index);

    QModelIndexList multiSelection = ui.tree->selectionModel()->selectedRows();
    int multiSelectCount = multiSelection.count();
    QStringList includedList;
    bool isMultiselect = false;

    if (multiSelectCount > 1) {

      // selection control makes sure that all are on the same level so we can
      // use any to derived download root

      isMultiselect = true;
      path = model->path(index.parent());

      includedList = getSelectionFilteringPatterns(multiSelection);
    }

    TransferDialog t(true, false, remote, path, model->isFolder(index),
                     remoteType, _remoteMode, isMultiselect, includedList,
                     this);
    if (t.exec() == QDialog::Accepted) {

      if (t.getDryRun() || t.getTaskId() == "") {

        QString src = t.getSource();
        QString dst = t.getDest();
        QStringList args = t.getOptions();
        QString info;

        if (t.getDryRun()) {
          args << "--dry-run";
          info = QString("Dry run, %1 from %2").arg(t.getMode()).arg(src);
        } else {
          info = QString("%1 from %2").arg(t.getMode()).arg(src);
        }

        emit addTransfer(info, src, dst, args, QUuid::createUuid().toString(),
                         "", QUuid::createUuid().toString());

      } else {
        emit addSavedTransfer(t.getTaskId(), t.getDryRun(), t.getAddToQueue());
      }
    }
  });

  //!!! QObject::connect(ui.actionCopyTo
  QObject::connect(ui.actionCopyTo, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    const QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
    if (selection.isEmpty()) {
      return;
    }
    const QModelIndex index = selection.front();

    const QString path = model->path(index).path();
    const QString src = remote + ":" + path;
    const QString name = RemoteOps::lastComponent(path);
    const QString curDir = remote + ":" + model->path(index.parent()).path();
    const QString def = joinRclonePath(curDir, name);

    bool ok = false;
    QString dst = QInputDialog::getText(
        this, tr("Copy to"), tr("Destination (remote:path or local path)"),
        QLineEdit::Normal, def, &ok);
    dst = dst.trimmed();
    if (!ok || dst.isEmpty()) {
      return;
    }
#ifdef Q_OS_WIN
    // rclone converts '\' to '/' for local paths; a bare drive "D:" is the
    // drive-relative "D:name", so treat it as the drive root "D:/". Only an
    // ASCII letter is a drive (rclone's IsDriveLetter): a remote named with a
    // Unicode letter keeps "X:" as its base folder
    dst = QDir::fromNativeSeparators(dst);
    if (dst.size() == 2 && dst[0].unicode() < 0x80 && dst[0].isLetter() &&
        dst[1] == ':') {
      dst += '/';
    }
#endif
    // a relative path without "remote:" would resolve against the rclone
    // process working directory (unseen by the user): resolve it against the
    // folder of the selected file instead
    const int colonPos = dst.indexOf(':');
    const int slashPos = dst.indexOf('/');
    if (QDir::isRelativePath(dst) &&
        (colonPos < 0 || (slashPos >= 0 && slashPos < colonPos))) {
      dst = joinRclonePath(curDir, dst);
    }
    // rclone fails a file source copied to a directory-like destination
    if (dst.endsWith('/') || dst.endsWith(':')) {
      dst = joinRclonePath(dst, name);
    }
    // a destination that is the file itself would be a silent no-op job
    if (dst == src) {
      return;
    }

    emit addTransfer("Copy to " + dst, src, dst,
                     buildCopytoArgs(src, dst) +
                         GetDefaultOptionsList("defaultRcloneOptions"),
                     QUuid::createUuid().toString(), "",
                     QUuid::createUuid().toString());
  });

  //!!! QObject::connect(ui.actionUploadFromUrl
  QObject::connect(ui.actionUploadFromUrl, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    const QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
    if (selection.isEmpty()) {
      return;
    }
    const QModelIndex index = selection.front();

    // plain string: the root has the path "", QDir("") would become "."
    const QString destDir = remote + ":" + model->path(index).path();

    UrlUploadDialog dlg(destDir, this);
    if (dlg.exec() != QDialog::Accepted) {
      return;
    }
    const QString url = dlg.url();

    emit addTransfer(
        "Upload from URL " + url, url, destDir,
        buildCopyurlArgs(url, destDir,
                         dlg.autoName() ? QString() : dlg.fileName(),
                         dlg.noClobber()) +
            GetDefaultOptionsList("defaultRcloneOptions"),
        QUuid::createUuid().toString(), "", QUuid::createUuid().toString());
  });

  //!!! QObject::connect(ui.actionServe
  QObject::connect(ui.actionServe, &QAction::triggered, this, [=]() {
    const QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
    if (selection.isEmpty()) {
      return;
    }
    const QModelIndex index = selection.front();

    // plain string: the root has the path "", QDir("") would become "."
    const QString fs = remote + ":" + model->path(index).path();
    emit serveRequested(fs);
  });

  //!!! QObject::connect(ui.getTree
  QObject::connect(ui.getTree, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path = model->path(index).path();
    QString pathMsg =
        metrix.elidedText((isLocal ? QDir::toNativeSeparators(path) : path),
                          Qt::ElideMiddle, 500);

    QString toolTip = "\"" + remote + ":" +
                      (isLocal ? QDir::toNativeSeparators(path) : path) + "\"";

    QProcess *process = new QProcess;
    ApplyRcloneEnvironment(process);
    process->setProgram(GetRclone());
    process->setArguments(
        QStringList() << "tree"
                      << "-d" << GetRcloneConf() << GetRemoteModeRcloneOptions()
                      << GetDefaultOptionsList("defaultRcloneOptions")
                      << remote + ":" + path);
    process->setProcessChannelMode(QProcess::MergedChannels);
    ProgressDialog *progress =
        new ProgressDialog("Show directories tree", "Running... ",
                           QString("rclone tree -d ") + "\"" +
                               metrix.elidedText(remote, Qt::ElideMiddle, 150) +
                               ":" + pathMsg + "\"",
                           process, NULL, false, false, toolTip);
    progress->expand();
    progress->allowToClose();
    //    progress->resize(566, 350);
    progress->deleteWhenClosed(process);
    progress->show();
  });

  //!!! QObject::connect(ui.getSize
  QObject::connect(ui.getSize, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QString progressMsg;
    QModelIndexList multiSelection = ui.tree->selectionModel()->selectedRows();
    int multiSelectCount = multiSelection.count();

    // Elided....Text base measure
    // progress dialog uses the same fonts
    QFontMetrics metrix(ui.elidedMeasure->font());

    if (multiSelectCount == 0)
      return;

    QString toolTip;
    QStringList includedList;
    QStringList includedListFinal;

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();
    QString path = model->path(index).path();

    QString pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;
    QProcess *process = new QProcess;

    if (multiSelectCount > 1) {

      path = model->path(index.parent()).path();
      pathMsg = isLocal ? QDir::toNativeSeparators(path) : path;
      progressMsg =
          QString("Size of selected %1 items in ").arg(multiSelectCount) +
          "\"" + metrix.elidedText(remote, Qt::ElideMiddle, 150) + ":" +
          metrix.elidedText(pathMsg, Qt::ElideMiddle, 500) + "\"";

      includedList = getSelectionFilteringPatterns(multiSelection);

      // as we run rclone directly here we have to add --filter
      for (int i = 0; i < includedList.count(); ++i) {
        includedListFinal << "--filter";
        includedListFinal << "+ " + includedList.at(i);
      }
      includedListFinal << "--filter"
                        << "- *";

    } else {

      toolTip = "\"" + remote + ":" + pathMsg + "\"";

      progressMsg = QString("Size of ") + "\"" +
                    metrix.elidedText(remote, Qt::ElideMiddle, 150) + ":" +
                    metrix.elidedText(pathMsg, Qt::ElideMiddle, 500) + "\"";

    } // if (multiSelectCount > 1)

    ApplyRcloneEnvironment(process);
    process->setProgram(GetRclone());
    process->setArguments(QStringList()
                          << "size" << GetRcloneConf()
                          << GetRemoteModeRcloneOptions()
                          << GetDefaultOptionsList("defaultRcloneOptions")
                          << remote + ":" + path << includedListFinal);
    process->setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog *progress =
        new ProgressDialog("Get Size", "Running... ", progressMsg, process,
                           NULL, false, false, toolTip);

    progress->expand();
    progress->allowToClose();
    progress->deleteWhenClosed(process);
    progress->show();
  });

  //!!! Object::connect(ui.export
  QObject::connect(ui.export_, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path_info = model->path(index).path();
    QString pathMsg = isLocal ? QDir::toNativeSeparators(path_info) : path_info;

    QDir path = model->path(index);

    ExportDialog e(remote, path, this);

    if (e.exec() == QDialog::Accepted) {
      // opens the destination, runs lsjson and streams the entries to it
      ProgressDialog *progress =
          startExport(remote, pathMsg, e.getOptions(), e.getDestination(),
                      e.onlyFilenames(), this);
      if (!progress) {
        return;
      }

      progress->allowToClose();
      // startExport made it the parent of its process and file
      progress->deleteWhenClosed(nullptr);
      progress->show();
    }
  });

  QObject::connect(ui.actionTools, &QAction::triggered, this, [=]() {
    if (mButtonToolsState) {
      mButtonToolsState = false;
      ui.frameTools->hide();
      ui.buttonTools->setDown(false);

    } else {
      mButtonToolsState = true;
      ui.frameTools->show();
      ui.buttonTools->setDown(true);

      QPropertyAnimation *animation =
          new QPropertyAnimation(ui.frameTools, "maximumHeight");
      animation->setDuration(100);
      animation->setStartValue(0);
      animation->setEndValue(150);
      animation->start(QPropertyAnimation::DeleteWhenStopped);
    }
  });

  QObject::connect(ui.actionNewMount, &QAction::triggered, this, [=]() {
    QString remoteMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path_info = model->path(index).path();
    QString pathMsg = isLocal ? QDir::toNativeSeparators(path_info) : path_info;

    QString path = model->path(index).path();

    QDir path_mount = model->path(index);

#if defined(Q_OS_WIN)
    // on Windows we check if WinFsp is installed
    QSettings winKey("HKEY_CLASSES_ROOT\\Installer\\Dependencies",
                     QSettings::NativeFormat);

    if (winKey.childGroups().contains("WinFsp", Qt::CaseInsensitive)) {
#endif
#if defined(Q_OS_MACOS)
      // on macOS we check if macFUSE is installed

      const QFileInfo outputDir("/Library/Filesystems/macfuse.fs/");

      if (outputDir.exists()) {

#endif

        MountDialog e(remote, path_mount, remoteType, remoteMode, this);

        if (e.exec() == QDialog::Accepted) {

          QStringList args = e.getOptions();

          emit addNewMount(remote + ":" + path, e.getMountPoint(), remoteType,
                           args, e.getScript(), QUuid::createUuid().toString(),
                           "");
        }

#if defined(Q_OS_WIN)
      } else {

        QMessageBox::information(
            this, "FUSE for Windows (WinFsp) warning",
            QString(
                R"(<p>To run "rclone mount" on Windows,<br />you will need to )"
                R"(download and install:<br /><br />)"
                R"(<a href="https://winfsp.dev/">FUSE for Windows (WinFsp)</a><br /></p>)"));
      }
#endif

#if defined(Q_OS_MACOS)
    } else {

      QMessageBox::information(
          this, "macFUSE warning",
          QString(
              R"(<p>To run "rclone mount" on macOS,<br />you will need to )"
              R"(download and install:<br /><br />)"
              R"(<a href="https://macfuse.github.io">macFUSE</a></p>)"));
    }
#endif
  });

  QObject::connect(ui.actionCheck, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path_info = model->path(index).path();
    QString pathMsg = isLocal ? QDir::toNativeSeparators(path_info) : path_info;

    QDir path = model->path(index);
    CheckDialog e(remote, path, remoteType, this);

    if (e.exec() == QDialog::Accepted) {
      QString source = e.getSource();

      QProcess *process = new QProcess;
      ApplyRcloneEnvironment(process);
      process->setProgram(GetRclone());

      process->setArguments(QStringList()
                            << GetRcloneConf() << e.getOptions()
                            << GetRemoteModeRcloneOptions()
                            << GetDefaultOptionsList("defaultRcloneOptions"));
      process->setProcessChannelMode(QProcess::MergedChannels);

      QString checkcommand = "Integity check";
      if (!e.isCheck()) {
        checkcommand = "Integrity cryptcheck";
      }

      ProgressDialog *progress = new ProgressDialog(
          checkcommand, "Running... ",
          "rclone " + e.getOptions().join(" ") + " " +
              GetRemoteModeRcloneOptions().join(" ") + " " +
              GetDefaultOptionsList("defaultRcloneOptions").join(" "),
          process, NULL, false);

      progress->expand();
      progress->allowToClose();
      progress->deleteWhenClosed(process);
      progress->show();
    }
  });

  QObject::connect(ui.actionDedupe, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    QModelIndex index = ui.tree->selectionModel()->selectedRows().front();

    QString path_info = model->path(index).path();
    QString pathMsg = isLocal ? QDir::toNativeSeparators(path_info) : path_info;

    QDir path = model->path(index);
    DedupeDialog e(remote, path, remoteType, this);

    if (e.exec() == QDialog::Accepted) {

      QProcess *process = new QProcess;
      ApplyRcloneEnvironment(process);
      process->setProgram(GetRclone());

      process->setArguments(QStringList()
                            << GetRcloneConf() << e.getOptions()
                            << GetRemoteModeRcloneOptions()
                            << GetDefaultOptionsList("defaultRcloneOptions"));

      process->setProcessChannelMode(QProcess::MergedChannels);

      ProgressDialog *progress = new ProgressDialog(
          "rclone dedupe", "Running... ",
          "rclone " + e.getOptions().join(" ") + " " +
              GetRemoteModeRcloneOptions().join(" ") + " " +
              GetDefaultOptionsList("defaultRcloneOptions").join(" "),
          process, NULL, false);

      progress->expand();
      progress->allowToClose();
      progress->deleteWhenClosed(process);
      progress->show();
    }
  });

  QObject::connect(ui.getInfo, &QAction::triggered, this, [=]() {
    setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    // Elided....Text
    QFontMetrics metrix(ui.elidedMeasure->font());

    QString toolTip = "\"" + remote + ":" + "\"";

    QProcess *process = new QProcess;
    ApplyRcloneEnvironment(process);
    process->setProgram(GetRclone());
    process->setArguments(QStringList()
                          << "about" << GetRcloneConf()
                          << GetRemoteModeRcloneOptions()
                          << GetDefaultOptionsList("defaultRcloneOptions")
                          << remote + ":");
    process->setProcessChannelMode(QProcess::MergedChannels);

    ProgressDialog *progress = new ProgressDialog(
        "Get remote Info", "Runnning... ",
        "rclone about \"" + metrix.elidedText(remote, Qt::ElideMiddle, 150) +
            ":\"",
        process, NULL, false, false, toolTip);

    progress->expand();
    progress->allowToClose();
    progress->deleteWhenClosed(process);
    progress->show();
  });

  QObject::connect(ui.cleanup, &QAction::triggered, this, [=]() {
    QString rMode =
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

    // Elided....Text
    QFontMetrics metrix(ui.elidedMeasure->font());

    QString toolTip = "\"" + remote + ":" + "\"";

    int button = QMessageBox::question(
        this, "Cleanup",
        QString("Are you sure you want to cleanup remote: \n\n %1 \n\nThis "
                "action is irreversible.")
            .arg("\"" + metrix.elidedText(remote, Qt::ElideMiddle, 250) +
                 ":\""),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (button == QMessageBox::Yes) {

      QProcess process;
      ApplyRcloneEnvironment(&process);
      process.setProgram(GetRclone());
      process.setArguments(QStringList()
                           << "cleanup" << GetRcloneConf()
                           << GetRemoteModeRcloneOptions()
                           << GetDefaultOptionsList("defaultRcloneOptions")
                           << remote + ":"
                           << "-vv");
      process.setProcessChannelMode(QProcess::MergedChannels);

      ProgressDialog progress(
          "Cleanup", "Runnning... ",
          "rclone cleanup \"" +
              metrix.elidedText(remote, Qt::ElideMiddle, 150) + ":\"",
          &process, NULL, false, false, toolTip);

      progress.expand();
      progress.allowToClose();
      progress.exec();

      // if view in Google trash we have to refresh it completely
      if (remoteType == "drive" && rMode == "trash") {

        clearPreemptiveQueues();

        // clear top folder's rows
        while (model->removeRow(0, mRootIndex)) {
        }

        ui.tree->selectionModel()->clear();
        ui.tree->selectionModel()->select(mRootIndex,
                                          QItemSelectionModel::Select |
                                              QItemSelectionModel::Rows);
        model->refresh(mRootIndex);
        QTimer::singleShot(0, ui.tree, SLOT(setFocus()));

        ui.path->setAlignment(Qt::AlignLeft);
        setPathText(QString());

        mPreemptiveLoadingListDone.insert(itemOf(mRootIndex));
        QTimer::singleShot(200, Qt::CoarseTimer, this,
                           SLOT(initialModelLoading()));
      }
    }
  });

  QObject::connect(
      model, &ItemModel::drop, this,
      [=](const QDir &path, const QModelIndex &parent) {
        const QString dropMode =
            setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), remoteType);

        activateWindow();
        QDir destPath = model->path(parent);
        QString dest = QFileInfo(path.path()).isDir()
                           ? destPath.filePath(path.dirName())
                           : destPath.path();

        QStringList empty;
        TransferDialog t(false, true, remote, dest, true, remoteType,
                         dropMode, false, empty, this);
        t.setSource(path.path());

        if (t.exec() == QDialog::Accepted) {
          QString src = t.getSource();
          QString dst = t.getDest();

          QStringList args = t.getOptions();
          emit addTransfer(QString("%1 from %2").arg(t.getMode()).arg(src), src,
                           dst, args, QUuid::createUuid().toString(), "",
                           QUuid::createUuid().toString());
        }
      });

  QObject::connect(ui.tree, &QWidget::customContextMenuRequested, this,
                   [=](const QPoint &pos) {
                     setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(),
                                   remoteType);

                     QMenu menu;
                     menu.setToolTipsVisible(true);
                     menu.addAction(ui.refresh);
                     menu.addSeparator();
                     menu.addAction(ui.mkdir);
                     menu.addAction(ui.rename);
                     menu.addAction(ui.copy);
                     menu.addAction(ui.move);
                     menu.addAction(ui.purge);
                     menu.addSeparator();
                     menu.addAction(ui.actionNewMount);
                     menu.addAction(ui.stream);
                     menu.addAction(ui.upload);
                     menu.addAction(ui.actionUploadFromUrl);
                     menu.addAction(ui.actionServe);
                     menu.addAction(ui.download);
                     menu.addAction(ui.actionCopyTo);
                     menu.addSeparator();
                     menu.addAction(ui.getSize);
                     menu.addAction(ui.getTree);
                     menu.addAction(ui.link);
                     menu.addAction(ui.export_);
                     menu.addAction(ui.actionCheck);
                     if (mCanDedupe) {
                       menu.addAction(ui.actionDedupe);
                     }
                     menu.exec(ui.tree->viewport()->mapToGlobal(pos));
                   });

  // the generic hint; a rootless remote below replaces it
  ui.path->setPlaceholderText(tr("Type a path and press Enter"));

  if (isLocal) {
    QHash<QString, QPersistentModelIndex> drives;

    // QDir::drives is fast
    for (const auto &drive : QDir::drives()) {
      QString path = drive.path();
      QModelIndex index = model->addRoot(QDir::toNativeSeparators(path), path);
      drives.insert(path, index);
    }

#if (QT_VERSION >= QT_VERSION_CHECK(5, 4, 0)) && !(defined Q_OS_WIN)
    QThread *thread = new QThread(this);
    thread->start();

    QObject *worker = new QObject();
    worker->moveToThread(thread);

    QTimer::singleShot(0, worker, [=]() {
      QStorageInfo info;
      info.refresh();

      // QStorageInfo::mountedVolumes is slow :(
      for (const auto &volume : info.mountedVolumes()) {
        QString name = volume.name();
        if (!name.isEmpty()) {
          QString path = volume.rootPath();
          QString item =
              QString("%1 (%2)").arg(QDir::toNativeSeparators(path)).arg(name);
          // only the drives added above get a label: a volume mounted below
          // one of them has no root here (drives.value() gives an invalid
          // index for it), and the label must not change the drive's path
          QTimer::singleShot(0, this, [=]() {
            model->setRootLabel(drives.value(path), item);
          });
        }
      }

      thread->quit();
      thread->deleteLater();
      worker->deleteLater();
    });
#endif

    ui.tree->selectionModel()->selectionChanged(QItemSelection(),
                                                QItemSelection());
  } else {
    QModelIndex index = model->addRoot("/", root);
    ui.tree->selectionModel()->select(
        index, QItemSelectionModel::SelectCurrent | QItemSelectionModel::Rows);
    mRootIndex = index;

    mPreemptiveLoadingListDone.insert(itemOf(index));

    if (remoteTypeNeedsPathEntry(remoteType)) {
      // the top level cannot be listed: no expand and no preloading, the user
      // types where to go
      ui.path->setPlaceholderText(
          tr("Enter an Internet Archive item identifier and press Go"));
      mPathText.clear();
      ui.path->clear();
      QTimer::singleShot(0, ui.path, [=]() { ui.path->setFocus(); });
    } else {
      ui.tree->expand(index);
      QTimer::singleShot(200, Qt::CoarseTimer, this,
                         SLOT(initialModelLoading()));
    }
  }

  // Ctrl+W closes the tab like its x button: the tab widget is found at
  // activation time (after addTab the parent is its QStackedWidget, and the
  // widget may have been built with no parent)
  QShortcut *closeTab = new QShortcut(QKeySequence::Close, this);
  QObject::connect(closeTab, &QShortcut::activated, this, [this]() {
    QTabWidget *tabs = nullptr;
    for (QWidget *w = parentWidget(); w && !tabs; w = w->parentWidget()) {
      tabs = qobject_cast<QTabWidget *>(w);
    }
    if (!tabs) {
      return;
    }
    const int idx = tabs->indexOf(this);
    if (idx < 0) {
      return;
    }
    // the same path as the tab's x: slotCloseTab, deleteLater, removeTab
    emit tabs->tabCloseRequested(idx);
  });

  // the path field: type a path and press Enter or Go (Ctrl+L focuses it)
  QObject::connect(ui.path, &QLineEdit::returnPressed, this,
                   &RemoteWidget::goToEnteredPath);
  QObject::connect(ui.goPath, &QToolButton::clicked, this,
                   &RemoteWidget::goToEnteredPath);
  // Esc in the field gives back the path of the selection
  QShortcut *escape = new QShortcut(QKeySequence(Qt::Key_Escape), ui.path);
  escape->setContext(Qt::WidgetShortcut);
  QObject::connect(escape, &QShortcut::activated, this, [=]() {
    ui.path->setText(mPathText);
    ui.tree->setFocus();
  });
  addAction(ui.actionGoToPath);
  // the keys work while this remote's tab is current (a hidden widget never
  // matches a shortcut), also with the button row hidden and for the actions
  // that live only in a menu
  for (QAction *a :
       {ui.refresh, ui.mkdir, ui.rename, ui.purge, ui.upload, ui.download,
        ui.getInfo, ui.getSize, ui.getTree, ui.link, ui.actionNewMount,
        ui.stream, ui.move, ui.actionCopyTo, ui.actionServe}) {
    addAction(a);
  }
  QObject::connect(ui.actionGoToPath, &QAction::triggered, this, [=]() {
    ui.path->setFocus();
    ui.path->selectAll();
  });

  QObject::connect(ui.shared, &QAction::triggered, [=]() {
    ui.cb_GoogleDriveMode->setDisabled(true);

    ui.tree->hideColumn(0);
    ui.tree->hideColumn(1);
    ui.tree->hideColumn(2);

    QTimer::singleShot(0, this, SLOT(switchRemoteType()));
  });
}

RemoteWidget::~RemoteWidget() {
  // the question about the backend's features (queryBackendFeatures)
  StopChildProcesses(this);
}

// The selection writes the path of the selected folder here. While the user
// types in the field it keeps their text; Esc and Go bring mPathText back.
void RemoteWidget::setPathText(const QString &text) {
  mPathText = text;
  if (!ui.path->hasFocus()) {
    ui.path->setText(text);
  }
}

// True while a file of a typed root still waits for its icon: IconCache holds
// the Item pointers, and removing the root now would free them under it
// (Item::~Item defers only the children that are still being listed). The whole
// subtree is checked, a typed root can have expanded folders.
static bool subtreeWaitsForIcons(const Item *item) {
  for (const Item *child : item->childs) {
    if (child->state == Item::LoadingIcon || subtreeWaitsForIcons(child)) {
      return true;
    }
  }
  return false;
}

bool RemoteWidget::typedRootsWaitForIcons() const {
  for (int r = 0; r < model->rowCount(QModelIndex()); ++r) {
    const QModelIndex top = model->index(r, 0, QModelIndex());
    if (top == QModelIndex(mRootIndex)) {
      continue;
    }
    if (subtreeWaitsForIcons(static_cast<const Item *>(top.internalPointer()))) {
      return true;
    }
  }
  return false;
}

// Enter in the path field or Go: the typed path becomes the selected root
// (the one that already has that path, or a new one), listed on expand.
void RemoteWidget::goToEnteredPath() {
  // while a Drive mode switch waits the field shows its own text
  if (ui.path->isReadOnly()) {
    return;
  }
  const QString p = normalizeEnteredPath(ui.path->text(), mRemote, mIsLocal);
  if (p.isEmpty()) {
    return;
  }

  QModelIndex idx;
  const QString wanted = QDir(p).path();
  for (int r = 0; r < model->rowCount(QModelIndex()); ++r) {
    const QModelIndex top = model->index(r, 0, QModelIndex());
    if (model->path(top).path().compare(
            wanted, mIsLocal ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0) {
      idx = top;
      break;
    }
  }
  if (!idx.isValid()) {
    idx = model->addRoot(mIsLocal ? QDir::toNativeSeparators(p) : p, p);
  }

  // the focus moves first: the selection handler writes "remote:path" into
  // the field only while the field does not have the focus
  ui.tree->setFocus();
  ui.tree->selectionModel()->setCurrentIndex(
      idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  ui.tree->expand(idx);
  // the selection may not have changed (the same path again): show it anyway
  ui.path->setText(mPathText);
}

// Hides or shows the row of icons above the files list of this remote tab.
// Buttons that were already hidden for other reasons stay hidden. For Google
// Drive remotes the drive mode selector stays visible.
void RemoteWidget::setButtonsHidden(bool hidden) {
  const auto toolButtons = ui.buttons->findChildren<QToolButton *>();
  for (QToolButton *button : toolButtons) {
    if (hidden) {
      if (button->isVisibleTo(ui.buttons)) {
        button->setProperty("hiddenByPreference", true);
        button->hide();
      }
    } else if (button->property("hiddenByPreference").toBool()) {
      button->setProperty("hiddenByPreference", false);
      button->show();
    }
  }

  if (hidden) {
    // close the tools panel, its button is not reachable anymore
    mButtonToolsState = false;
    ui.buttonTools->setDown(false);
    ui.frameTools->hide();
  }

  ui.buttons->setVisible(!hidden ||
                         ui.cb_GoogleDriveMode->isVisibleTo(ui.buttons));
}

QString setRemoteMode(int index, const QString &remoteType) {

  QString mode = "main";

  if (remoteType == "drive") {
    switch (index) {
    case 1:
      mode = "shared";
      break;
    case 2:
      mode = "trash";
      break;
    }
  }

  // also "main" for the other types: the mode a Drive tab left here would
  // otherwise reach a crypt or alias remote that wraps a Drive
  GetSettings()->setValue("Settings/remoteMode", mode);
  return mode;
}

void RemoteWidget::initialModelLoading() {
  QMutexLocker locker(&preemptiveLoadingProcessorMutex);

  // model and mRootIndex in private
  QModelIndex index = mRootIndex;

  // rowCount() starts the root listing; while it runs the only child is the
  // loading row. A finished root may also hold a single folder or the listing
  // error row, so test the loading state, not the row count.
  model->rowCount(index);
  if (model->isLoading(model->index(0, 0, index))) {
    // try again later
    QTimer::singleShot(200, Qt::CoarseTimer, this, SLOT(initialModelLoading()));
  } else {

    for (int i = 0; i < model->rowCount(index); ++i) {
      if (model->isFolder(model->index(i, 0, index))) {
        mPreemptiveLoadingList.append(model->index(i, 0, index));
      }
    }

    QTimer::singleShot(0, this, SLOT(preemptiveLoadingProcessor()));
  }
  return;
}

void RemoteWidget::preemptiveLoadingProcessor() {

  QMutexLocker locker(&preemptiveLoadingProcessorMutex);

  // don't do preloading for local drives
  if (mRemoteType == "local") {
    clearPreemptiveQueues();
    return;
  }

  if (!mPreemptiveLoading) {
    return;
  }

  // update aggressivness of preloading every few secs
  mCountLevel++;
  if ((mCountLevel % 30) == 0) {

    mCountLevel = 1;

    auto settings = GetSettings();

    if (settings->value("Settings/preemptiveLoading").toBool()) {
      mPreemptiveLoading = true;
    } else {
      mPreemptiveLoading = false;
    }

    int preemptiveLoadingLevel =
        settings->value("Settings/preemptiveLoadingLevel").toInt();

    if (preemptiveLoadingLevel == 0) {
      mMaxRcloneLsProcessCount = 10;
    }
    if (preemptiveLoadingLevel == 1) {
      mMaxRcloneLsProcessCount = 20;
    }
    if (preemptiveLoadingLevel == 2) {
      mMaxRcloneLsProcessCount = 40;
    }
  }

  bool runAgain = false;

  dropForgottenIndexes();

  QModelIndex tmpIndex;
  QModelIndexList tmpList;
  int tmpCount;

  tmpCount = mPreemptiveLoadingListPending.count();

  if (tmpCount > 0) {

    for (int i = tmpCount - 1; i >= 0; i--) {

      tmpIndex = mPreemptiveLoadingListPending.at(i);

      // a folder removed since it was queued
      if (!tmpIndex.isValid()) {
        mPreemptiveLoadingListPending.removeAt(i);
        continue;
      }

      if (!model->isLoading(model->index(0, 0, tmpIndex))) {
        tmpIndex = mPreemptiveLoadingListPending.takeAt(i);
        // preload children
        for (int j = 0; j < model->rowCount(tmpIndex); ++j) {
          if (model->isFolder(model->index(j, 0, tmpIndex))) {
            mPreemptiveLoadingList.append(model->index(j, 0, tmpIndex));
            mPreemptiveLoadingListDups = true;
          }
        }
      }
    }
  }

  tmpList.clear();
  tmpCount = mPreemptiveLoadingList.count();

  if (tmpCount > 0) {
    if (global.rcloneLsProcessCount < mMaxRcloneLsProcessCount) {

      // remove duplicates if new indexes were added
      if (mPreemptiveLoadingListDups) {
        // the last of the same folder stays: it is processed first
        QSet<const Item *> seen;
        tmpList.reserve(tmpCount);
        for (int i = tmpCount - 1; i >= 0; --i) {
          tmpIndex = mPreemptiveLoadingList.at(i);
          const Item *item = itemOf(tmpIndex);
          if (!seen.contains(item) &&
              !mPreemptiveLoadingListDone.contains(item) &&
              !mPreemptiveLoadingListDoneNodes.contains(item)) {
            seen.insert(item);
            tmpList.append(tmpIndex);
          }
        }
        std::reverse(tmpList.begin(), tmpList.end());
        mPreemptiveLoadingList = tmpList;
        mPreemptiveLoadingListDups = false;
      }

      // one refresh starts one rclone lsjson process
      int rcloneLsProcessesFreeCount =
          mMaxRcloneLsProcessCount - global.rcloneLsProcessCount;

      while (rcloneLsProcessesFreeCount > 0 &&
             !mPreemptiveLoadingList.isEmpty()) {
        // process from the bottom so last clicked folder is processed first
        const QModelIndex index = mPreemptiveLoadingList.takeLast();

        // a folder removed since it was queued
        if (!index.isValid()) {
          continue;
        }

        const Item *item = itemOf(index);
        if (!mPreemptiveLoadingListDone.contains(item) &&
            !mPreemptiveLoadingListDoneNodes.contains(item)) {
          // force model update
          model->index(1, 0, index).isValid();
          rcloneLsProcessesFreeCount--;
          mPreemptiveLoadingListDoneNodes.insert(item);
        }
      }
      runAgain = true;
    } else {
      runAgain = true;
    }
  } else {
    if (mPreemptiveLoadingListPending.count() > 0) {
      runAgain = true;
    }
  }

  if (runAgain) {
    QTimer::singleShot(300, Qt::CoarseTimer, this,
                       SLOT(preemptiveLoadingProcessor()));
  }

  return;
}

void RemoteWidget::switchRemoteType() {
  QMutexLocker locker(&preemptiveLoadingProcessorMutex);

  // clear preemptive loading lists
  clearPreemptiveQueues();

  // we can only switch when pending preemptive loading jobs are finished and
  // root is not reloading
  if (global.rcloneLsProcessCount == 0 &&
      !model->isLoading(model->index(0, 0, mRootIndex)) &&
      !typedRootsWaitForIcons()) {

    mCount = 0;

    // the blinking text must not stay in a field that has the focus
    if (ui.path->hasFocus()) {
      ui.tree->setFocus();
    }

    ui.cb_GoogleDriveMode->setDisabled(false);
    model->setRemoteMode(
        setRemoteMode(ui.cb_GoogleDriveMode->currentIndex(), mRemoteType));

    // the typed roots keep the content of the old view: remove them, from the
    // last row down (the rows of the other roots do not move)
    for (int r = model->rowCount(QModelIndex()) - 1; r >= 0; --r) {
      if (model->index(r, 0, QModelIndex()).internalPointer() !=
          mRootIndex.internalPointer()) {
        model->removeRow(r, QModelIndex());
      }
    }

    //!!!!!!!!! ???
    // clear top folder's rows
    while (model->removeRow(0, mRootIndex)) {
    }

    ui.tree->selectionModel()->clear();
    ui.tree->selectionModel()->select(
        mRootIndex, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    model->refresh(mRootIndex);
    QTimer::singleShot(0, ui.tree, SLOT(setFocus()));

    ui.tree->showColumn(0);
    ui.tree->showColumn(1);
    ui.tree->showColumn(2);
    ui.path->setAlignment(Qt::AlignLeft);
    setPathText(QString());
    mPreemptiveLoadingListDone.insert(itemOf(mRootIndex));
    QTimer::singleShot(200, Qt::CoarseTimer, this, SLOT(initialModelLoading()));
    ui.path->setReadOnly(false);

  } else {

    // there are still rclone ls jobs running - we wait; the field shows the
    // blinking text, so it cannot be typed into until the switch ends
    ui.path->setReadOnly(true);
    mCount++;
    ui.path->setAlignment(Qt::AlignHCenter);

    if (mCount % 2 == 0) {
      if (ui.path->text().isEmpty()) {
        ui.path->setText(
            "*****    Please wait - finishing background jobs    *****");
      } else {
        ui.path->clear();
      }
    }

    QTimer::singleShot(300, Qt::CoarseTimer, this, SLOT(switchRemoteType()));
  }
}

void RemoteWidget::processSelection(const QItemSelection &selected,
                                    const QItemSelection &deselected) {
  if (deselected.empty()) {
  }

  if (selected.empty())
    return;

  QItemSelectionModel *selectionModel = ui.tree->selectionModel();
  QItemSelection selection = selectionModel->selection();

  const QModelIndex parent = ui.tree->currentIndex().parent();
  const QModelIndex currentItem = ui.tree->currentIndex();

  //  QModelIndexList multiSelectionRows =
  //      ui.tree->selectionModel()->selectedRows();
  //  int multiSelectCount = multiSelectionRows.count();

  QItemSelection invalid;
  QItemSelection valid;

  Q_FOREACH (QModelIndex index, selection.indexes()) {

    if (index.parent() == parent) {
      valid.select(index, index);
      continue;
    }

    invalid.select(index, index);
  }

  // for remotes with many roots (e.g. Windows with more than one drive) we dont
  // allow selecting more than one

  if (model->isTopLevel(currentItem)) {

    Q_FOREACH (QModelIndex multiIndex, valid.indexes()) {

      if (multiIndex.row() == currentItem.row())
        continue;

      if (model->isTopLevel(multiIndex)) {
        invalid.select(multiIndex, multiIndex);
      }
    }
  }

  selectionModel->select(invalid, QItemSelectionModel::Deselect);
}

QStringList RemoteWidget::getSelectionFilteringPatterns(
    const QModelIndexList &multiSelection) {

  QStringList includePatternsList;

  int multiSelectionCount = multiSelection.count();

  if (multiSelectionCount == 0) {
    return includePatternsList;
  }

  for (int i = 0; i < multiSelectionCount; ++i) {
    QModelIndex index = multiSelection.at(i);
    QDir path = model->path(index);

    /*
     *  rclone filtering uses its own patterns parser
     *  we have to esacape ? [ ] { } * \
     *  otherwise items containing these characters will be missed
     */
    QString itemName = path.dirName();
    itemName.replace("\\", "\\\\");
    itemName.replace("[", "\\[");
    itemName.replace("]", "\\]");
    itemName.replace("?", "\\?");
    itemName.replace("{", "\\{");
    itemName.replace("}", "\\}");
    itemName.replace("*", "\\*");

    if (model->isFolder(index)) {
      // directory
      includePatternsList << "/" + itemName + "/**";
    } else {
      // file
      includePatternsList << "/" + itemName;
    }
  }

  return includePatternsList;
}

void RemoteWidget::refreshAfterMove() {
  // a folder that left the tree is not refreshed (an invalid index would
  // stand for the model root: the loop below never ended on it)
  if (!mSrcIndex.isValid() || !mDestIndex.isValid()) {
    return;
  }

  if (model->isLoading(model->index(0, 0, mSrcIndex))) {

    QTimer::singleShot(300, Qt::CoarseTimer, this, SLOT(refreshAfterMove()));

  } else {

    // check if any parent is loading
    // start with mDestIndex and go to the top;
    QModelIndex top = mDestIndex;
    bool isAnyParentLoading = false;
    while (top.isValid() && !model->isTopLevel(top)) {
      if (model->isLoading(model->index(0, 0, top))) {
        isAnyParentLoading = true;
      }
      top = top.parent();
    }

    if (!isAnyParentLoading) {
      model->refresh(mDestIndex);
    }
  }

  return;
}

void RemoteWidget::clearPreemptiveQueues() {

  // clear preemptive loading lists
  mPreemptiveLoadingList.clear();
  mPreemptiveLoadingListDone.clear();
  mPreemptiveLoadingListDoneNodes.clear();
  mPreemptiveLoadingList.clear();
  mPreemptiveLoadingListPending.clear();

  return;
}

void RemoteWidget::forgetRemovedRows(const QModelIndex &parent, int first,
                                     int last) {
  // the removed items, read without model->index(): a folder never listed
  // would start its listing from in here
  QSet<const Item *> removed;
  if (parent.isValid()) {
    const Item *parentItem = static_cast<const Item *>(parent.internalPointer());
    for (int r = first; r <= last && r < parentItem->childs.count(); ++r) {
      removed.insert(parentItem->childs.at(r));
    }
  } else {
    // the roots: the invisible root item is always listed
    for (int r = first; r <= last; ++r) {
      const QModelIndex top = model->index(r, 0, QModelIndex());
      if (top.isValid()) {
        removed.insert(static_cast<const Item *>(top.internalPointer()));
      }
    }
  }
  // only folders are queued: the loading row, which goes away with every
  // listing, has nothing to look for
  removed.removeIf([](const Item *item) { return !item->isFolder; });
  if (removed.isEmpty()) {
    return;
  }

  // every queued index is alive here: the earlier removals blanked theirs
  const auto isRemoved = [&removed](const Item *item) {
    for (; item; item = item->parent) {
      if (removed.contains(item)) {
        return true;
      }
    }
    return false;
  };
  const auto blank = [&isRemoved](QModelIndexList &list) {
    for (QModelIndex &index : list) {
      if (isRemoved(itemOf(index))) {
        index = QModelIndex();
      }
    }
  };
  // in place, not removed: this can run while the processor walks a queue
  blank(mPreemptiveLoadingList);
  blank(mPreemptiveLoadingListPending);
  mPreemptiveLoadingListDone.removeIf(isRemoved);
  mPreemptiveLoadingListDoneNodes.removeIf(isRemoved);
}

void RemoteWidget::dropForgottenIndexes() {
  mPreemptiveLoadingList.removeAll(QModelIndex());
  mPreemptiveLoadingListPending.removeAll(QModelIndex());
}

void RemoteWidget::setBackendFeatures(
    const std::optional<BackendFeatures> &features) {
  mFeatures = features;
  if (!mFeatures) {
    return;
  }
  const QString notSupported =
      tr("The %1 backend does not support this").arg(mRemoteType);
  if (!mFeatures->publicLink) {
    ui.link->setToolTip(notSupported);
    ui.link->setStatusTip(notSupported);
  }
  if (!mFeatures->about) {
    ui.getInfo->setToolTip(notSupported);
    ui.getInfo->setStatusTip(notSupported);
  }
  if (!mFeatures->cleanUp) {
    ui.cleanup->setToolTip(notSupported);
    ui.cleanup->setStatusTip(notSupported);
  }
  if (mFeatures->duplicateFiles && !mCanDedupe) {
    mCanDedupe = true;
    // in the Tools menu and the context menu (the old tools panel with its
    // Dedupe button is never shown)
    mToolsMenu->insertAction(ui.cleanup, ui.actionDedupe);
  }
  applyBackendFeatures();
}

void RemoteWidget::applyBackendFeatures() {
  if (!mFeatures) {
    return;
  }
  if (!mFeatures->publicLink) {
    ui.link->setEnabled(false);
  }
  if (!mFeatures->about) {
    ui.getInfo->setEnabled(false);
  }
  if (!mFeatures->cleanUp) {
    ui.cleanup->setEnabled(false);
  }
}

void RemoteWidget::updateServeAction() {
  // a folder (the root too) that is not a Drive shared or trashed view
  bool folderSelected = false;
  const QModelIndexList selection = ui.tree->selectionModel()->selectedRows();
  if (selection.count() == 1) {
    const QModelIndex index = selection.at(0);
    const bool driveView = mRemoteType == "drive" &&
                           (ui.cb_GoogleDriveMode->currentIndex() == 1 ||
                            ui.cb_GoogleDriveMode->currentIndex() == 2);
    folderSelected = !model->isLoading(index) && !model->isSpecial(index) &&
                     model->isFolder(index) && !driveView;
  }
  // a daemon that is starting or failed is waited for or started again by the
  // serve dialog; a stopped one is there without a usable rclone
  const bool daemonUsable =
      global.daemon && global.daemon->state() != RcloneDaemon::State::Stopped;

  ui.actionServe->setEnabled(folderSelected && daemonUsable);
  if (folderSelected && !daemonUsable) {
    ui.actionServe->setToolTip(tr("Requires the rclone backend"));
    ui.actionServe->setStatusTip(tr("Requires the rclone backend"));
  } else {
    ui.actionServe->setToolTip(mServeToolTip);
    ui.actionServe->setStatusTip(mServeStatusTip);
  }
}
