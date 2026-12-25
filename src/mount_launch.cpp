#include "mount_launch.h"

#if defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD)
#include <sys/param.h>
#include <sys/ucred.h>

#include <sys/mount.h>
#endif

MountLaunch buildMountLaunch(const QStringList &args,
                             const QProcessEnvironment &base,
                             const RcCredentials &creds) {
  static const QRegularExpression credentialFlag(
      QRegularExpression::anchoredPattern("--rc-(user|pass)(=.*)?"),
      QRegularExpression::DotMatchesEverythingOption);

  MountLaunch ml;
  ml.creds = creds;
  for (int i = 0; i < args.size(); ++i) {
    const QString &arg = args.at(i);
    const QRegularExpressionMatch m = credentialFlag.match(arg);
    if (m.hasMatch()) {
      if (m.capturedLength(2) == 0 && i + 1 < args.size()) {
        ++i; // the value of "--rc-user x"
      }
      continue;
    }
    ml.args << arg;
  }
  ml.rcEnabled = args.contains("--rc");
  ml.env = base;
  if (ml.rcEnabled) {
    applyRcCredentials(ml.env, creds);
  }
  return ml;
}

namespace {

QString fusermountProgram(
    const std::function<QString(const QString &)> &findExecutable) {
  QString program = findExecutable("fusermount");
  if (program.isEmpty()) {
    program = findExecutable("fusermount3");
  }
  if (program.isEmpty()) {
    // the start fails with an error which names the program
    program = "fusermount";
  }
  return program;
}

// The octal escapes of /proc/self/mountinfo: a space is written as \040.
QByteArray unescapeMountInfo(const QByteArray &field) {
  if (!field.contains('\\')) {
    return field;
  }
  QByteArray out;
  out.reserve(field.size());
  for (qsizetype i = 0; i < field.size(); ++i) {
    if (field.at(i) == '\\' && i + 3 < field.size()) {
      bool ok = false;
      const int code = field.mid(i + 1, 3).toInt(&ok, 8);
      if (ok) {
        out.append(static_cast<char>(code));
        i += 3;
        continue;
      }
    }
    out.append(field.at(i));
  }
  return out;
}

} // namespace

QStringList fuseUnmountCommand(
    const QString &mountPoint,
    const std::function<QString(const QString &)> &findExecutable) {
  return {fusermountProgram(findExecutable), "-u", mountPoint};
}

QStringList fuseForceUnmountCommand(
    const QString &mountPoint,
    const std::function<QString(const QString &)> &findExecutable) {
#if defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD)
  Q_UNUSED(findExecutable);
  return {"umount", "-f", mountPoint};
#else
  return {fusermountProgram(findExecutable), "-u", "-z", mountPoint};
#endif
}

QStringList withDefaultMountOptions(const QStringList &args,
                                    const QStringList &defaults) {
  // "mount", the source and the mount point
  constexpr qsizetype positional = 3;
  return args.mid(0, positional) + defaults + args.mid(positional);
}

QString normalizeMountPoint(const QString &text) {
  const QString path = text.trimmed();
#if !defined(Q_OS_WIN)
  if (path == QLatin1String("~")) {
    return QDir::homePath();
  }
  if (path.startsWith(QLatin1String("~/"))) {
    return QDir::homePath() + path.mid(1);
  }
#endif
  return path;
}

QUrl fixedRcUrl(const QStringList &args) {
  static const QString flag = QStringLiteral("--rc-addr");
  QString addr;
  for (qsizetype i = 0; i < args.size(); ++i) {
    const QString &arg = args.at(i);
    if (arg == flag && i + 1 < args.size()) {
      addr = args.at(++i);
    } else if (arg.startsWith(flag + QLatin1Char('='))) {
      addr = arg.mid(flag.size() + 1);
    } else if (arg.startsWith(QLatin1String("--rc-cert"))) {
      return QUrl(); // https with a certificate this client cannot check
    }
  }
  static const QRegularExpression hostPort(QRegularExpression::anchoredPattern(
      QStringLiteral("(localhost|127\\.0\\.0\\.1|\\[::1\\]|):(\\d{1,5})")));
  const QRegularExpressionMatch m = hostPort.match(addr);
  const int port = m.captured(2).toInt();
  if (!m.hasMatch() || port < 1 || port > 65535) {
    return QUrl();
  }
  const QString host =
      m.capturedLength(1) == 0 ? QStringLiteral("127.0.0.1") : m.captured(1);
  return QUrl(QStringLiteral("http://%1:%2/").arg(host).arg(port));
}

int countMountInfoEntries(const QByteArray &mountInfo, const QString &path) {
  const QByteArray wanted = QFile::encodeName(path);
  int count = 0;
  for (const QByteArray &line : mountInfo.split('\n')) {
    // "36 35 98:0 /root /mount/point rw,noatime ... - fuse.rclone r: rw"
    const QList<QByteArray> fields = line.split(' ');
    if (fields.size() > 4 && unescapeMountInfo(fields.at(4)) == wanted) {
      ++count;
    }
  }
  return count;
}

int mountsAt(const QString &path) {
#if defined(Q_OS_LINUX)
  QFile file(QStringLiteral("/proc/self/mountinfo"));
  if (!file.open(QIODevice::ReadOnly)) {
    return -1;
  }
  return countMountInfoEntries(file.readAll(), path);
#elif defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD)
  struct statfs *mounts = nullptr;
  // MNT_NOWAIT: the known state, no file system is asked
  const int total = getmntinfo(&mounts, MNT_NOWAIT);
  if (total <= 0) {
    return -1;
  }
  const QByteArray wanted = QFile::encodeName(path);
  int count = 0;
  for (int i = 0; i < total; ++i) {
    if (wanted == mounts[i].f_mntonname) {
      ++count;
    }
  }
  return count;
#else
  Q_UNUSED(path);
  return -1;
#endif
}

VfsUploads parseVfsUploads(const QJsonObject &stats) {
  VfsUploads uploads;
  const QJsonValue cache = stats.value(QLatin1String("diskCache"));
  if (!cache.isObject()) {
    return uploads;
  }
  const QJsonObject o = cache.toObject();
  uploads.hasCache = true;
  uploads.inProgress = o.value(QLatin1String("uploadsInProgress")).toInt();
  uploads.queued = o.value(QLatin1String("uploadsQueued")).toInt();
  return uploads;
}
