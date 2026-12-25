#pragma once
#include <QtCore>
#include <functional>

#include "rc_client.h"

// How a mount is started (I-5: the rc credentials go through the environment of
// the mount process, never through its argv).
struct MountLaunch {
  QStringList args;
  QProcessEnvironment env;
  RcCredentials creds;
  bool rcEnabled = false;
};

// Removes every token matching ^--rc-(user|pass)(=.*)?$ and, for the form
// without '=', the value token that follows it; all other tokens keep their
// order. rcEnabled = `args` contains the token "--rc". env = `base`, plus
// applyRcCredentials(creds) only when rcEnabled. `creds` is stored either way.
MountLaunch buildMountLaunch(const QStringList &args,
                             const QProcessEnvironment &base,
                             const RcCredentials &creds);

// The program and arguments which unmount the FUSE mount at `mountPoint`:
// fusermount, or fusermount3 when only fuse3 is installed. `findExecutable`
// returns the path of a program in PATH, or an empty string.
QStringList fuseUnmountCommand(
    const QString &mountPoint,
    const std::function<QString(const QString &)> &findExecutable =
        [](const QString &program) {
          return QStandardPaths::findExecutable(program);
        });

// `args` ("mount", source, mount point, options...) with the default mount
// options inserted before its own options: rclone takes the last value of a
// repeated flag, so what the task or the dialog sets wins over the defaults.
QStringList withDefaultMountOptions(const QStringList &args,
                                    const QStringList &defaults);

// The program and arguments which detach the FUSE mount at `mountPoint` also
// while programs still use it: a lazy unmount on Linux ("fusermount -u -z"),
// "umount -f" on macOS and FreeBSD.
QStringList fuseForceUnmountCommand(
    const QString &mountPoint,
    const std::function<QString(const QString &)> &findExecutable =
        [](const QString &program) {
          return QStandardPaths::findExecutable(program);
        });

// `text` as typed in a mount point field: trimmed, and "~" or "~/..." becomes
// the home folder (rclone gets no shell which would do it).
QString normalizeMountPoint(const QString &text);

// The rc address of a mount with a fixed --rc-addr port in `args` (the last one
// wins), or an invalid URL: port 0, another form of the flag's value, TLS or no
// --rc-addr. The mount reports a port 0 in its output only.
QUrl fixedRcUrl(const QStringList &args);

// How many entries of `mountInfo`, the text of /proc/self/mountinfo, are
// mounted at exactly `path` (an absolute path without links).
int countMountInfoEntries(const QByteArray &mountInfo, const QString &path);

// How many file systems are mounted at exactly `path`, -1 when this system
// cannot tell. Never touches `path` itself: a dead FUSE mount would block.
int mountsAt(const QString &path);

// The files a VFS cache has still to upload.
struct VfsUploads {
  // false: the reply has no disk cache (--vfs-cache-mode off)
  bool hasCache = false;
  int inProgress = 0;
  int queued = 0;
  int pending() const { return inProgress + queued; }
};

// Reads the reply of the rc call vfs/stats.
VfsUploads parseVfsUploads(const QJsonObject &stats);
