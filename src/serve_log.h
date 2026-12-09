#pragma once
#include <QtCore>

#include "rclone_log.h"

// Which serve a line of the private rcd's log belongs to. Every serve runs in
// the one daemon and writes to its one log, and rclone names no serve in a
// line, so a line is matched to a running serve by
// - its message holding the serve's address or id: "WebDav Server started on
//   [http://127.0.0.1:4321/]", "Serving FTP on 127.0.0.1:2121", the
//   "unexpected error" lines of the HTTP servers (byAddress);
// - its source file being in the package of the serve's type
//   ("webdav/webdav.go:567" for "GET from 127.0.0.1:50000", "ftp/ftp.go:305"
//   for the FTP commands). With two serves of one type such a line goes to
//   both: nothing in it tells them apart.
struct ServeLogTarget {
  QString id;   // empty while a (re)start waits for rclone's answer
  QString type; // rclone's serve type: "webdav" also for webdav-webui
  QString addr; // as serve/start and serve/list report it; empty with no id
};

// `msg` names `addr` (host:port) as a whole: "127.0.0.1:80" is not found in
// "127.0.0.1:8080", nor "7.0.0.1:80" in "127.0.0.1:80". An empty addr never
// matches.
bool serveLogNamesAddress(const QString &msg, const QString &addr);

// The line names the target's address or id. Never a line of the rc server
// ("rcserver/rcserver.go"): at DEBUG it writes the parameters of every rc
// call, the password of a serve/start among them, and the address a new
// serve asks for may be one an earlier serve had.
bool serveLogBelongsByAddress(const RcloneLogEvent &e, const ServeLogTarget &t);

// A line of the rc server (its source is in "rcserver/").
bool serveLogIsRcServer(const RcloneLogEvent &e);

// The line comes from the source of a serve of this type: the directory of
// its "source" ("webdav" in "webdav/webdav.go:567") is the type's package
// (dlna: also "upnpav"). For s3 a file "s3.go" does not count: the S3
// backend's s3/s3.go logs from the same directory name.
bool serveLogBelongsByType(const RcloneLogEvent &e, const QString &type);

// byAddress or byType. Text lines (not JSON) belong to no serve.
bool serveLogBelongs(const RcloneLogEvent &e, const ServeLogTarget &t);
