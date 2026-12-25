#pragma once

#include "pch.h"

struct Item {
  Item() {}

  ~Item() {
    for (auto child : childs) {
      release(child);
    }
  }

  // Frees an item taken out of the tree. A folder that is still being listed
  // or a file that still waits for its icon is only marked: the listing or
  // the icon lookup holds its pointer and frees it when it ends.
  static void release(Item *item) {
    if (item->isLoading() || item->state == LoadingIcon) {
      item->isDeleted = true;
    } else {
      delete item;
    }
  }

  bool isLoading() const { return state == Loading1 || state == Loading2; }

  int num() const {
    Q_ASSERT(parent);
    return parent->childs.indexOf(const_cast<Item *>(this));
  }

  Item *parent = nullptr;

  enum State { Unknown, Loading1, Loading2, Ready, Special, LoadingIcon };

  State state = Unknown;
  bool isFolder = false;
  bool isDeleted = false;
  QString name;
  QDir path;
  QString modified;
  qint64 size = -1; // -1 = unknown (folders, backends without sizes)
  // the storage class of a file (rclone's "Tier": S3 STANDARD, GLACIER,
  // Azure Hot, ...); empty for folders and backends without one
  QString tier;

  QVector<Item *> childs;
};

class IconCache;
class ItemSorter;
struct ListEntry;

class ItemModel : public QAbstractItemModel {
  Q_OBJECT
public:
  ItemModel(IconCache *icons, const QString &remote, QObject *parent);
  ~ItemModel();

  const QDir &path(const QModelIndex &index) const;
  bool isLoading(const QModelIndex &index) const;
  void refresh(const QModelIndex &index);
  // After a rename on the remote: the item's path and the paths of the items
  // already listed under it follow the new name. Does nothing for the model
  // root (an invalid index) and for a special row.
  void rename(const QModelIndex &index, const QString &name);
  // Changes only the shown name of a root added by addRoot() (a drive label);
  // its path stays. Does nothing for any other index.
  void setRootLabel(const QModelIndex &index, const QString &label);
  bool isTopLevel(const QModelIndex &index) const;
  bool isFolder(const QModelIndex &index) const;
  // true for rows that are neither a file nor a folder: the loading spinner
  // and the warning row shown when a listing failed (Item::Special)
  bool isSpecial(const QModelIndex &index) const;

  // Converts one parsed lsjson entry into a child Item of parent.
  static Item *itemFromEntry(const ListEntry &e, Item *parent);

  QModelIndex addRoot(const QString &name, const QString &path);

  // The Google Drive mode ("main", "shared" or "trash") the folders are listed
  // with. It belongs to this remote view: each tab has its own.
  void setRemoteMode(const QString &mode) { mRemoteMode = mode; }

  // test hook: true when the last load() listed through the rc daemon
  bool lastLoadUsedRc() const { return mLastLoadUsedRc; }

  QModelIndex index(int row, int column,
                    const QModelIndex &parent) const override;
  QModelIndex parent(const QModelIndex &index) const override;
  bool hasChildren(const QModelIndex &parent) const override;
  int rowCount(const QModelIndex &parent) const override;
  int columnCount(const QModelIndex &parent) const override;
  void sort(int column, Qt::SortOrder order) override;
  QVariant data(const QModelIndex &index, int role) const override;
  QVariant headerData(int section, Qt::Orientation orientation,
                      int role) const override;

  bool removeRows(int row, int count, const QModelIndex &parent) override;

  Qt::ItemFlags flags(const QModelIndex &index) const override;

  bool canDropMimeData(const QMimeData *data, Qt::DropAction action, int row,
                       int column, const QModelIndex &parent) const override;
  bool dropMimeData(const QMimeData *data, Qt::DropAction action, int row,
                    int column, const QModelIndex &parent) override;

signals:
  void getIcon(Item *item, const QPersistentModelIndex &index);
  void drop(const QDir &path, const QModelIndex &parent);
  // an rc listing failed because the rclone config is encrypted and locked
  void configLocked();
  // the first listed file with a storage class (Tier): the view shows the
  // Tier column, hidden until then
  void tierSeen();

private:
  Item *mRoot;

  QString mRemote;
  QString mRemoteMode = QStringLiteral("main");

  QHash<QString, QIcon> mLoadedIcons;

  bool mFolderIcons;
  bool mFileIcons;

  QIcon mDriveIcon;
  QIcon mFolderIcon;
  QIcon mFileIcon;

  QFont mFixedFont;

  int mSortColumn = 0;
  bool mTierSeen = false;
  Qt::SortOrder mSortOrder = Qt::AscendingOrder;

  QMutex mRcloneLsProcessCountMutex;

  Item *get(const QModelIndex &index) const;
  void load(const QPersistentModelIndex &parentIndex, Item *parent);

  void sortRecursive(Item *item, const ItemSorter &sorter);
  void sort(const QModelIndex &parent, Item *item);

  // rclone lsjson processes count;
  int mLocalRcloneLsProcessCount = 0;

  bool mLastLoadUsedRc = false;
};
