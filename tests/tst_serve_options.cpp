#include <QtTest>

#include "rb_test_support.h"
#include "serve_manager.h"
#include "serve_options.h"
#include "utils.h"

class TestServeOptions : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  // T-SOPT-DEFAULT: the preference's default, and a saved value (even empty)
  // wins over it.
  void T_SOPT_DEFAULT() {
    auto settings = GetSettings();
    settings->remove(QStringLiteral("Settings/serve"));
    QCOMPARE(defaultServeOptions(),
             QStringLiteral("--stats 5s --stats-one-line --log-level INFO"));
    QCOMPARE(QString(kDefaultServeOptions), defaultServeOptions());
    settings->setValue(QStringLiteral("Settings/serve"), QString());
    QCOMPARE(defaultServeOptions(), QString());
    settings->setValue(QStringLiteral("Settings/serve"),
                       QStringLiteral("--log-level DEBUG"));
    QCOMPARE(defaultServeOptions(), QStringLiteral("--log-level DEBUG"));
    settings->remove(QStringLiteral("Settings/serve"));

    // the default itself: stats every 5 s on one line, INFO
    const ServeOptions o =
        parseServeOptions(splitServeOptions(kDefaultServeOptions));
    QVERIFY2(o.error.isEmpty(), qPrintable(o.error));
    QVERIFY(o.params.isEmpty());
    QVERIFY(o.ignored.isEmpty());
    QCOMPARE(o.output.statsMs, 5000);
    QVERIFY(o.output.statsOneLine);
    QVERIFY(!o.output.statsOneLineDate);
    QCOMPARE(o.output.logLevel, RcloneLogLevel::Info);
    QCOMPARE(o.output.statsLogLevel, RcloneLogLevel::Info);
  }

  // T-SOPT-SPLIT: the mount's rule, plus lines.
  void T_SOPT_SPLIT() {
    QCOMPARE(splitServeOptions(QString()), QStringList());
    QCOMPARE(splitServeOptions(QStringLiteral("  --a  b \n\n --c=\"d e\"\n")),
             (QStringList{"--a", "b", "--c=d e"}));
    QCOMPARE(splitServeOptions(QStringLiteral("--exclude \"my file.txt\" -v")),
             (QStringList{"--exclude", "my file.txt", "-v"}));
  }

  // T-SOPT-PARAMS: everything that is not about the log goes to serve/start
  // as a flat parameter.
  void T_SOPT_PARAMS() {
    const ServeOptions o = parseServeOptions(
        {"--dir-cache-time", "1m", "--no-modtime", "--vfs-cache-mode=full",
         "--exclude", "*.tmp", "--exclude", "*.bak", "--read-only=false",
         "--min-size", "-1", "--transfers", "8", "--disable-dir-list"});
    QVERIFY2(o.error.isEmpty(), qPrintable(o.error));
    QCOMPARE(o.params.value("dir_cache_time"), QJsonValue("1m"));
    QCOMPARE(o.params.value("no_modtime"), QJsonValue(true));
    QCOMPARE(o.params.value("vfs_cache_mode"), QJsonValue("full"));
    QCOMPARE(o.params.value("exclude"),
             QJsonValue(QJsonArray{"*.tmp", "*.bak"}));
    QCOMPARE(o.params.value("read_only"), QJsonValue("false"));
    // a negative number is a value, not an option
    QCOMPARE(o.params.value("min_size"), QJsonValue("-1"));
    QCOMPARE(o.params.value("transfers"), QJsonValue("8"));
    QCOMPARE(o.params.value("disable_dir_list"), QJsonValue(true));
    QCOMPARE(o.params.size(), 8);
    // no log option: rclone's NOTICE, no stats
    QCOMPARE(o.output.logLevel, RcloneLogLevel::Notice);
    QCOMPARE(o.output.statsMs, 0);
  }

  // T-SOPT-OUTPUT: the logging options act on the output, the backend's own
  // are ignored.
  void T_SOPT_OUTPUT() {
    ServeOptions o = parseServeOptions(
        {"--stats=2m30s", "--stats-one-line-date", "--stats-one-line-date-format",
         "15:04 ", "--stats-unit", "bits", "--stats-log-level", "notice",
         "--log-level=ERROR", "-vv", "--log-file", "/tmp/x.log", "-P",
         "--use-json-log", "--stats-file-name-length=0", "--color", "NEVER"});
    QVERIFY2(o.error.isEmpty(), qPrintable(o.error));
    QVERIFY(o.params.isEmpty());
    QCOMPARE(o.output.statsMs, 150000);
    QVERIFY(o.output.statsOneLineDate);
    QVERIFY(!o.output.statsOneLine);
    QCOMPARE(o.output.statsOneLineDateFormat, QStringLiteral("15:04 "));
    QVERIFY(o.output.statsBits);
    QCOMPARE(o.output.statsLogLevel, RcloneLogLevel::Notice);
    // --log-level wins over -vv, as in rclone
    QCOMPARE(o.output.logLevel, RcloneLogLevel::Error);
    QCOMPARE(o.ignored,
             (QStringList{"--log-file /tmp/x.log", "-P", "--use-json-log",
                          "--stats-file-name-length=0", "--color NEVER"}));

    QCOMPARE(parseServeOptions({"-v"}).output.logLevel, RcloneLogLevel::Info);
    QCOMPARE(parseServeOptions({"-vv"}).output.logLevel, RcloneLogLevel::Debug);
    QCOMPARE(parseServeOptions({"-v", "--verbose"}).output.logLevel,
             RcloneLogLevel::Debug);
    QCOMPARE(parseServeOptions({"--verbose=2"}).output.logLevel,
             RcloneLogLevel::Debug);
    QCOMPARE(parseServeOptions({"-q"}).output.logLevel, RcloneLogLevel::Error);
    QCOMPARE(parseServeOptions({"--quiet"}).output.logLevel,
             RcloneLogLevel::Error);
    QCOMPARE(parseServeOptions({"--log-level", "debug"}).output.logLevel,
             RcloneLogLevel::Debug);
    // later options win
    o = parseServeOptions({"--stats-one-line", "--stats-one-line=false"});
    QVERIFY(!o.output.statsOneLine);
    QCOMPARE(parseServeOptions({"--stats", "5s", "--stats", "0"}).output.statsMs,
             0);
    // at most once a second
    QCOMPARE(parseServeOptions({"--stats", "200ms"}).output.statsMs, 1000);
    QCOMPARE(parseServeOptions({"--stats", "off"}).output.statsMs, 0);
  }

  // T-SOPT-REFUSED: what cannot be used is named, and nothing is sent.
  void T_SOPT_REFUSED() {
    const auto error = [](const QStringList &tokens) {
      const ServeOptions o = parseServeOptions(tokens);
      if (!o.error.isEmpty()) {
        // never half of the options
        if (!o.params.isEmpty()) {
          return QStringLiteral("params kept");
        }
      }
      return o.error;
    };
    QCOMPARE(error({"--a", "1", "stray", "word"}),
             QStringLiteral("stray: not an option"));
    QCOMPARE(error({"-x"}), QStringLiteral("-x: use the long form of the option"));
    QCOMPARE(error({"--dir-cache-time", "1m", "--addr", ":80"}),
             QStringLiteral("--addr: use the Address field"));
    QCOMPARE(error({"--user=a"}),
             QStringLiteral("--user: use the User and Password fields"));
    QCOMPARE(error({"--pass", "x"}),
             QStringLiteral("--pass: use the User and Password fields"));
    QCOMPARE(error({"--type", "ftp"}), QStringLiteral("--type: set by the dialog"));
    QCOMPARE(error({"--fs", "x:"}), QStringLiteral("--fs: set by the dialog"));
    QVERIFY(error({"--auth-key", "a,b"}).startsWith("--auth-key: credentials"));
    QVERIFY(error({"--webui-secret", "s"}).startsWith("--webui-secret: credentials"));
    QVERIFY(error({"--rc-pass", "s"}).startsWith("--rc-pass: credentials"));
    QCOMPARE(error({"--_config", "{}"}), QStringLiteral("--_config: not an option"));
    QCOMPARE(error({"--", "x"}), QStringLiteral("--: not an option"));
    QCOMPARE(error({"--log-level", "LOUD"}),
             QStringLiteral("--log-level LOUD: invalid log level (DEBUG, INFO, "
                            "NOTICE or ERROR)"));
    QCOMPARE(error({"--log-level"}), QStringLiteral("--log-level: needs a value"));
    QCOMPARE(error({"--stats", "soon"}),
             QStringLiteral("--stats soon: invalid duration"));
    QCOMPARE(error({"--stats-unit=kb"}),
             QStringLiteral("--stats-unit=kb: bits or bytes"));
    QCOMPARE(error({"--stats-one-line=maybe"}),
             QStringLiteral("--stats-one-line=maybe: invalid value"));
    QCOMPARE(error({}), QString());
  }

  // T-SOPT-DURATION: fs.Duration's units.
  void T_SOPT_DURATION() {
    QCOMPARE(parseServeDurationMs("5s"), std::optional<qint64>(5000));
    QCOMPARE(parseServeDurationMs("1m30s"), std::optional<qint64>(90000));
    QCOMPARE(parseServeDurationMs("500ms"), std::optional<qint64>(500));
    QCOMPARE(parseServeDurationMs("1.5h"), std::optional<qint64>(5400000));
    QCOMPARE(parseServeDurationMs("2d"), std::optional<qint64>(172800000));
    QCOMPARE(parseServeDurationMs("10"), std::optional<qint64>(10000));
    QCOMPARE(parseServeDurationMs("off"), std::optional<qint64>(0));
    QCOMPARE(parseServeDurationMs("5x"), std::nullopt);
    QCOMPARE(parseServeDurationMs(""), std::nullopt);
    QCOMPARE(parseServeDurationMs("-5"), std::nullopt);
  }

  // T-SOPT-LAYOUT: rclone's default date layout and a custom one.
  void T_SOPT_LAYOUT() {
    QCOMPARE(goLayoutToQtFormat("2006/01/02 15:04:05 - "),
             QStringLiteral("yyyy'/'MM'/'dd' 'HH':'mm':'ss' - '"));
    const QDateTime t(QDate(2026, 12, 9), QTime(7, 5, 9, 42));
    QCOMPARE(t.toString(goLayoutToQtFormat("2006/01/02 15:04:05 - ")),
             QStringLiteral("2026/12/09 07:05:09 - "));
    QCOMPARE(t.toString(goLayoutToQtFormat("Mon 02 Jan 06 03:04:05.000 PM: ")),
             t.toString(QStringLiteral("ddd dd MMM yy hh:mm:ss.zzz AP")) +
                 QStringLiteral(": "));
    QCOMPARE(t.toString(goLayoutToQtFormat("it's ")), QStringLiteral("it's "));
  }

  // T-SOPT-STATS: rclone's stats text, one line and the block.
  void T_SOPT_STATS() {
    ServeOutputOptions o;
    o.statsOneLine = true;
    RcloneStats s;
    const QDateTime now(QDate(2026, 12, 9), QTime(7, 5, 9));
    QCOMPARE(serveStatsText(s, o, 5000, now),
             QStringLiteral("          0 B / 0 B, -, 0 B/s, ETA -"));
    s.bytes = 3000000;
    s.totalBytes = 6000000;
    s.speed = 1048576;
    s.eta = 3;
    s.transfers = 1;
    s.totalTransfers = 2;
    QCOMPARE(serveStatsText(s, o, 5000, now),
             QStringLiteral("    2.861 MiB / 5.722 MiB, 50%, 1.000 MiB/s, ETA 3s"));
    s.transferring = {RcloneTransferItem{"a%1.bin", 1000, 3000000, 33, 1048576,
                                         1048576, 2}};
    o.statsOneLineDate = true;
    o.statsBits = true;
    QCOMPARE(serveStatsText(s, o, 5000, now),
             QStringLiteral("2026/12/09 07:05:09 -     2.861 MiB / 5.722 MiB, "
                            "50%, 8.000 Mibit/s, ETA 3s (xfr#1/2)"));

    ServeOutputOptions block;
    QCOMPARE(serveStatsText(s, block, 65400, now),
             QStringLiteral("Transferred:   \t    2.861 MiB / 5.722 MiB, 50%, "
                            "1.000 MiB/s, ETA 3s\n"
                            "Transferred:            1 / 2, 50%\n"
                            "Elapsed time:       1m5.4s\n"
                            "Transferring:\n"
                            " * a%1.bin: 33% /2.861 MiB, 1.000 MiB/s, 2s"));
    RcloneStats idle;
    idle.errors = 2;
    idle.retryError = true;
    idle.listed = 4;
    QCOMPARE(serveStatsText(idle, block, 900, now),
             QStringLiteral("Transferred:   \t          0 B / 0 B, -, 0 B/s, ETA -\n"
                            "Errors:                 2 (retrying may help)\n"
                            "Checks:                 0 / 0, -, Listed 4\n"
                            "Elapsed time:         0.9s"));
  }

  // T-SOPT-DELTA: the counters since the baseline, the rates as they are.
  void T_SOPT_DELTA() {
    RcloneStats base, now;
    base.bytes = 100;
    base.totalBytes = 200;
    base.transfers = 1;
    base.totalTransfers = 2;
    base.listed = 5;
    now = base;
    now.bytes = 150;
    now.totalBytes = 300;
    now.transfers = 2;
    now.totalTransfers = 3;
    now.listed = 9;
    now.speed = 42;
    now.eta = 7;
    const RcloneStats d = serveStatsDelta(now, base);
    QCOMPARE(d.bytes, 50);
    QCOMPARE(d.totalBytes, 100);
    QCOMPARE(d.transfers, 1);
    QCOMPARE(d.totalTransfers, 1);
    QCOMPARE(d.listed, 4);
    QCOMPARE(d.speed, 42.0);
    QCOMPARE(d.eta, std::optional<qint64>(7));
  }

  // T-SOPT-START-PARAMS: the options follow the dialog's fields in serve/start
  // and replace a field of the same name.
  void T_SOPT_START_PARAMS() {
    ServeParams p;
    p.type = QStringLiteral("webdav");
    p.fs = QStringLiteral("loc:/x");
    p.readOnly = true;
    p.optionTokens = {"--read-only=false", "--dir-cache-time", "1m",
                      "--log-level", "INFO"};
    p.options = parseServeOptions(p.optionTokens);
    const QJsonObject o = serveStartParams(p);
    QCOMPARE(o.value("type"), QJsonValue("webdav"));
    QCOMPARE(o.value("fs"), QJsonValue("loc:/x"));
    QCOMPARE(o.value("addr"), QJsonValue("127.0.0.1:0"));
    QCOMPARE(o.value("read_only"), QJsonValue("false"));
    QCOMPARE(o.value("dir_cache_time"), QJsonValue("1m"));
    // the log options never reach rclone
    QVERIFY(!o.contains("log_level"));
    QCOMPARE(o.size(), 5);
  }
};

QTEST_MAIN(TestServeOptions)
#include "tst_serve_options.moc"
