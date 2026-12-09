#include "serve_log.h"

bool serveLogNamesAddress(const QString &msg, const QString &addr) {
  if (addr.isEmpty()) {
    return false;
  }
  qsizetype from = 0;
  while (true) {
    const qsizetype at = msg.indexOf(addr, from);
    if (at < 0) {
      return false;
    }
    const qsizetype end = at + addr.size();
    const bool startOk = at == 0 || (!msg.at(at - 1).isDigit() &&
                                     msg.at(at - 1) != QLatin1Char('.'));
    const bool endOk = end >= msg.size() || !msg.at(end).isDigit();
    if (startOk && endOk) {
      return true;
    }
    from = at + 1;
  }
}

bool serveLogIsRcServer(const RcloneLogEvent &e) {
  return e.source.startsWith(QLatin1String("rcserver/")) ||
         e.source.contains(QLatin1String("/rcserver/"));
}

bool serveLogBelongsByAddress(const RcloneLogEvent &e,
                              const ServeLogTarget &t) {
  if (e.kind == RcloneLogEvent::Kind::Text || serveLogIsRcServer(e)) {
    return false;
  }
  if (!t.id.isEmpty() && e.msg.contains(t.id)) {
    return true;
  }
  return !t.id.isEmpty() && serveLogNamesAddress(e.msg, t.addr);
}

bool serveLogBelongsByType(const RcloneLogEvent &e, const QString &type) {
  if (e.kind == RcloneLogEvent::Kind::Text || type.isEmpty()) {
    return false;
  }
  // "webdav/webdav.go:567": the directory and the file
  const QString file = e.source.section(QLatin1Char(':'), 0, 0);
  const QStringList parts = file.split(QLatin1Char('/'));
  if (parts.size() < 2) {
    return false;
  }
  const QString dir = parts.at(parts.size() - 2);
  const QString base = parts.last();
  if (type == QLatin1String("s3")) {
    return dir == QLatin1String("s3") && base != QLatin1String("s3.go");
  }
  if (type == QLatin1String("dlna")) {
    return dir == QLatin1String("dlna") || dir == QLatin1String("upnpav");
  }
  return dir == type;
}

bool serveLogBelongs(const RcloneLogEvent &e, const ServeLogTarget &t) {
  return serveLogBelongsByAddress(e, t) || serveLogBelongsByType(e, t.type);
}
