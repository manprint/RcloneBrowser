#include <QtTest>

#include "rclone_log.h"
#include "serve_log.h"

namespace {

// A JSON line as rclone 1.76 rcd -v --use-json-log writes it.
RcloneLogEvent line(const QString &level, const QString &msg,
                    const QString &source, const QString &object = {}) {
  QJsonObject o{{"time", "2026-12-08T21:00:00.000000+01:00"},
                {"level", level},
                {"msg", msg},
                {"source", source}};
  if (!object.isEmpty()) {
    o["object"] = object;
    o["objectType"] = "string";
  }
  return parseRcloneLogLine(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

ServeLogTarget target(const QString &id, const QString &type,
                      const QString &addr) {
  return ServeLogTarget{id, type, addr};
}

} // namespace

class TestServeLog : public QObject {
  Q_OBJECT

private slots:
  // T-SLOG-ADDR: an address is found as a whole only.
  void T_SLOG_ADDR() {
    QVERIFY(serveLogNamesAddress("WebDav Server started on "
                                 "[http://127.0.0.1:46231/]",
                                 "127.0.0.1:46231"));
    QVERIFY(serveLogNamesAddress("Serving FTP on 127.0.0.1:2121",
                                 "127.0.0.1:2121"));
    QVERIFY(serveLogNamesAddress("[::]:4321: unexpected error", "[::]:4321"));
    QVERIFY(!serveLogNamesAddress("on http://127.0.0.1:8080/", "127.0.0.1:80"));
    QVERIFY(!serveLogNamesAddress("on http://127.0.0.1:80/", "7.0.0.1:80"));
    QVERIFY(!serveLogNamesAddress("on http://10.0.0.1:80/", "0.0.1:80"));
    // the second occurrence counts when the first is part of a longer one
    QVERIFY(serveLogNamesAddress("127.0.0.1:800 and 127.0.0.1:80",
                                 "127.0.0.1:80"));
    QVERIFY(!serveLogNamesAddress("anything", QString()));
  }

  // T-SLOG-ROUTE: the lines of a real rcd log (rclone 1.76) go to the
  // serve they belong to.
  void T_SLOG_ROUTE() {
    const ServeLogTarget dav = target("webdav-97a614e0", "webdav",
                                      "127.0.0.1:46231");
    const ServeLogTarget http = target("http-c36504a5", "http",
                                       "127.0.0.1:36485");
    const ServeLogTarget ftp = target("ftp-1", "ftp", "127.0.0.1:2121");

    const auto started =
        line("notice", "WebDav Server started on [http://127.0.0.1:46231/]",
             "webdav/webdav.go:548", "Local file system at /w");
    QVERIFY(serveLogBelongsByAddress(started, dav));
    QVERIFY(serveLogBelongs(started, dav));
    QVERIFY(!serveLogBelongs(started, http));

    const auto get = line("info", "GET from 127.0.0.1:55978",
                          "webdav/webdav.go:567", "//a.txt");
    QVERIFY(!serveLogBelongsByAddress(get, dav));
    QVERIFY(serveLogBelongsByType(get, "webdav"));
    QVERIFY(serveLogBelongs(get, dav));
    QVERIFY(!serveLogBelongs(get, http));

    const auto httpStarted =
        line("notice", "HTTP Server started on [http://127.0.0.1:36485/]",
             "http/http.go:217", "Local file system at /w");
    QVERIFY(serveLogBelongs(httpStarted, http));
    QVERIFY(!serveLogBelongs(httpStarted, dav));

    const auto ftpCmd = line("info", "> LIST", "ftp/ftp.go:318", "1");
    QVERIFY(serveLogBelongs(ftpCmd, ftp));
    QVERIFY(!serveLogBelongs(ftpCmd, dav));

    // the rc reply names the id, but the rc server's lines belong to no serve
    // (T-SLOG-RCSERVER)
    const auto reply = line("debug",
                            "rc: \"serve/start\": reply map[addr:127.0.0.1:46231 "
                            "id:webdav-97a614e0]: <nil>",
                            "rcserver/rcserver.go:303");
    QVERIFY(!serveLogBelongs(reply, dav));
    QVERIFY(!serveLogBelongs(reply, http));

    // not a serve's: a listing of the backend, the rc server itself
    const auto vfs = line("info", "poll-interval is not supported by this remote",
                          "vfs/vfs.go:258", "Local file system at /w");
    QVERIFY(!serveLogBelongs(vfs, dav));
    QVERIFY(!serveLogBelongs(vfs, http));
    const auto rc = line("notice", "Serving remote control on "
                                   "http://127.0.0.1:5599/",
                         "rcserver/rcserver.go:124");
    QVERIFY(!serveLogBelongs(rc, dav));
  }

  // T-SLOG-TYPES: the package of each serve type, and the S3 backend's own
  // s3/s3.go, which is no serve's.
  void T_SLOG_TYPES() {
    QVERIFY(serveLogBelongsByType(line("info", "x", "s3/logger.go:40"), "s3"));
    QVERIFY(!serveLogBelongsByType(line("info", "x", "s3/s3.go:4000"), "s3"));
    QVERIFY(serveLogBelongsByType(line("info", "x", "dlna/cds.go:10"), "dlna"));
    QVERIFY(
        serveLogBelongsByType(line("info", "x", "upnpav/upnpav.go:1"), "dlna"));
    QVERIFY(serveLogBelongsByType(line("info", "x", "sftp/server.go:97"),
                                  "sftp"));
    QVERIFY(!serveLogBelongsByType(line("info", "x", "sftp/server.go:97"),
                                   "ftp"));
    QVERIFY(serveLogBelongsByType(line("info", "x", "nfs/server.go:1"), "nfs"));
    QVERIFY(serveLogBelongsByType(line("info", "x", "restic/restic.go:1"),
                                  "restic"));
    QVERIFY(!serveLogBelongsByType(line("info", "x", "main.go:1"), "webdav"));
    QVERIFY(!serveLogBelongsByType(line("info", "x", QString()), "webdav"));
    QVERIFY(!serveLogBelongsByType(line("info", "x", "webdav/webdav.go:1"),
                                   QString()));
  }

  // T-SLOG-STARTING: a serve waiting for rclone's answer (no id, no address)
  // gets its type's lines only; plain text lines belong to no serve.
  void T_SLOG_STARTING() {
    const ServeLogTarget starting = target(QString(), "webdav", QString());
    QVERIFY(serveLogBelongs(line("notice",
                                 "WebDav Server started on "
                                 "[http://127.0.0.1:1234/]",
                                 "webdav/webdav.go:548"),
                            starting));
    QVERIFY(!serveLogBelongsByAddress(
        line("notice", "on 127.0.0.1:1234", "x/y.go:1"), starting));
    RcloneLogEvent text = parseRcloneLogLine("panic: something 127.0.0.1:1234");
    QCOMPARE(text.kind, RcloneLogEvent::Kind::Text);
    QVERIFY(!serveLogBelongs(text, target("webdav-1", "webdav",
                                          "127.0.0.1:1234")));
  }

  // T-SLOG-RCSERVER: the rc server's lines (rcd at DEBUG) belong to no serve,
  // even when they name its id or address: the parameters of a serve/start
  // hold its password. The "Started serve" line of serve/rc.go does.
  void T_SLOG_RCSERVER() {
    const ServeLogTarget http = target("http-d4ef4125", "http",
                                       "127.0.0.1:36193");
    const auto params = line(
        "debug",
        "rc: \"serve/start\": with parameters map[addr:127.0.0.1:36193 "
        "fs:/d pass:SECRET type:http user:u]",
        "rcserver/rcserver.go:290");
    const auto reply = line(
        "debug",
        "rc: \"serve/start\": reply map[addr:127.0.0.1:36193 "
        "id:http-d4ef4125]: <nil>",
        "rcserver/rcserver.go:303");
    QVERIFY(serveLogIsRcServer(params));
    QVERIFY(serveLogIsRcServer(reply));
    QVERIFY(!serveLogBelongs(params, http));
    QVERIFY(!serveLogBelongs(reply, http));
    const auto started = line("debug", "Started serve http on 127.0.0.1:36193",
                              "serve/rc.go:180", "Local file system at /d");
    QVERIFY(!serveLogIsRcServer(started));
    QVERIFY(serveLogBelongs(started, http));
  }
};

QTEST_MAIN(TestServeLog)
#include "tst_serve_log.moc"
