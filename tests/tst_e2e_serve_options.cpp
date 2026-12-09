#include <QtNetwork>
#include <QtTest>
#include <QtWidgets>

#include "global.h"
#include "main_window.h"
#include "rb_test_support.h"
#include "rc_client.h"
#include "rclone_daemon.h"
#include "serve_job_widget.h"
#include "serve_manager.h"
#include "utils.h"

namespace {

QVBoxLayout *jobsLayout(MainWindow &w) {
  return w.findChild<QVBoxLayout *>(QStringLiteral("jobs"));
}

// The serve widgets in the jobs layout, newest first.
QList<ServeJobWidget *> serveJobs(MainWindow &w) {
  QList<ServeJobWidget *> out;
  QVBoxLayout *jobs = jobsLayout(w);
  for (int i = 0; i < jobs->count(); ++i) {
    if (auto *s = qobject_cast<ServeJobWidget *>(jobs->itemAt(i)->widget())) {
      out << s;
    }
  }
  return out;
}

QString urlOf(const ServeJobWidget *s) {
  return s->findChild<QLineEdit *>(QStringLiteral("url"))->text();
}

QString outputOf(const ServeJobWidget *s) {
  return s->findChild<QPlainTextEdit *>(QStringLiteral("output"))->toPlainText();
}

// The status code of GET `url`, 0 when it did not finish in 10 s.
int httpGetStatus(const QString &url) {
  QNetworkAccessManager nam;
  nam.setProxy(QNetworkProxy::NoProxy);
  QNetworkReply *reply = nam.get(QNetworkRequest(QUrl(url)));
  const bool done =
      QTest::qWaitFor([reply]() { return reply->isFinished(); }, 10000);
  const int status =
      done ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
           : 0;
  reply->abort();
  reply->deleteLater();
  return status;
}

// main.LogLevel of the backend ("INFO", "DEBUG"), "" without an answer.
QString backendLogLevel() {
  QString level;
  bool done = false;
  QObject context;
  global.daemon->client()->call(
      QStringLiteral("options/get"), QJsonObject(), &context,
      [&](const RcReply &reply) {
        level = reply.result.value(QStringLiteral("main"))
                    .toObject()
                    .value(QStringLiteral("LogLevel"))
                    .toString();
        done = true;
      },
      10000);
  if (!QTest::qWaitFor([&done]() { return done; }, 10000)) {
    return QString();
  }
  return level;
}

ServeParams withOptions(ServeParams p, const QStringList &tokens) {
  p.optionTokens = tokens;
  p.options = parseServeOptions(tokens);
  return p;
}

// A modal box that nobody expects would block the test: it is recorded and
// closed.
class ModalWatch : public QObject {
public:
  QStringList seen;

  ModalWatch() {
    mTimer.setInterval(50);
    connect(&mTimer, &QTimer::timeout, this, [this]() {
      QWidget *modal = QApplication::activeModalWidget();
      if (modal) {
        QString text = modal->windowTitle();
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
          text += QStringLiteral(" / ") + box->text();
        }
        seen << text;
        modal->close();
      }
    });
    mTimer.start();
  }

private:
  QTimer mTimer;
};

} // namespace

// The serve options (Default serve options + Extra options) against a real
// rcd and an isolated temporary config with one local remote (I-9): they
// reach rclone as serve/start parameters, and the logging ones shape the
// serve's output in the Jobs tab.
class TestE2eServeOptions : public QObject {
  Q_OBJECT

  QTemporaryDir mDir;

  QString tree() const { return mDir.filePath("w"); }

private slots:
  void initTestCase() {
    rbInitTestEnvironment();
    QVERIFY(!rbRclone().isEmpty());
    QVERIFY(mDir.isValid());
    const QString home = mDir.filePath("home");
    QVERIFY(QDir().mkpath(home));
    qputenv("HOME", home.toUtf8());
    qputenv("RCLONE_CACHE_DIR", mDir.filePath("cache").toUtf8());
    SetRclone(rbRclone());
    const QString conf = mDir.filePath("rclone.conf");
    QFile f(conf);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[loc]\ntype = local\n");
    f.close();
    SetRcloneConf(conf);

    QVERIFY(QDir().mkpath(tree()));
    for (const char *name : {"a b.txt", "secret.txt"}) {
      QFile file(QDir(tree()).filePath(QString::fromLatin1(name)));
      QVERIFY(file.open(QIODevice::WriteOnly));
      file.write("hi");
      file.close();
    }

    auto settings = GetSettings();
    settings->setValue(QStringLiteral("Settings/rclone"), rbRclone());
    settings->setValue(QStringLiteral("Settings/rcloneConf"), conf);
    settings->setValue(QStringLiteral("Settings/checkRcloneUpdates"), false);
    settings->setValue(QStringLiteral("Settings/checkRcloneBrowserUpdates"),
                       false);
    settings->setValue(QStringLiteral("Settings/notifyFinishedTransfers"),
                       false);
    settings->setValue(QStringLiteral("Settings/soundNotif"), false);
  }

  // T-E2E-SERVE-OPTIONS
  void T_E2E_SERVE_OPTIONS() {
    ModalWatch watch;
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QTRY_VERIFY_WITH_TIMEOUT(
        global.daemon && global.daemon->state() == RcloneDaemon::State::Running,
        20000);
    QCOMPARE(backendLogLevel(), QStringLiteral("INFO"));

    ServeParams base;
    base.type = QStringLiteral("http");
    base.fs = QStringLiteral("loc:") + tree();
    base.readOnly = true;

    // (1) a filter and a VFS option reach rclone; --stats 1s --stats-one-line
    // writes the serve's traffic once a second
    const ServeParams http = withOptions(
        base, {"--stats", "1s", "--stats-one-line", "--log-level", "INFO",
               "--exclude", "secret.txt", "--dir-cache-time", "1m"});
    QVERIFY(http.options.error.isEmpty());
    w.startServe(http);
    QTRY_COMPARE_WITH_TIMEOUT(serveJobs(w).size(), 1, 10000);
    ServeJobWidget *httpJob = serveJobs(w).first();
    QCOMPARE(httpJob->state(), ServeJobWidget::State::Serving);
    QCOMPARE(httpJob->findChild<QLineEdit *>(QStringLiteral("options"))->text(),
             QStringLiteral("--stats 1s --stats-one-line --log-level INFO "
                            "--exclude secret.txt --dir-cache-time 1m"));
    // the first line follows the baseline: the request comes after it
    QTRY_VERIFY2_WITH_TIMEOUT(
        outputOf(httpJob).contains(QStringLiteral("INFO  :           0 B / 0 B, "
                                                  "-, ")),
        qPrintable(outputOf(httpJob)), 5000);
    QCOMPARE(httpGetStatus(urlOf(httpJob) + QStringLiteral("a%20b.txt")), 200);
    QCOMPARE(httpGetStatus(urlOf(httpJob) + QStringLiteral("secret.txt")), 404);
    QTRY_VERIFY2_WITH_TIMEOUT(
        outputOf(httpJob).contains(QStringLiteral("INFO  :           2 B / 2 B, "
                                                  "100%")),
        qPrintable(outputOf(httpJob)), 6000);
    QVERIFY2(outputOf(httpJob).contains(QStringLiteral("HTTP Server started on")),
             qPrintable(outputOf(httpJob)));

    // (2) --log-level NOTICE: the requests (INFO) are not written
    const ServeParams quiet = withOptions(
        [&]() {
          ServeParams p = base;
          p.type = QStringLiteral("webdav");
          return p;
        }(),
        {"--log-level", "NOTICE"});
    w.startServe(quiet);
    QTRY_COMPARE_WITH_TIMEOUT(serveJobs(w).size(), 2, 10000);
    ServeJobWidget *davJob = serveJobs(w).first();
    QVERIFY(davJob != httpJob);
    QCOMPARE(httpGetStatus(urlOf(davJob) + QStringLiteral("a%20b.txt")), 200);
    QTest::qWait(1500);
    QVERIFY2(!outputOf(davJob).contains(QStringLiteral("GET from")),
             qPrintable(outputOf(davJob)));
    QVERIFY2(outputOf(davJob).contains(QStringLiteral("Serving on ")),
             qPrintable(outputOf(davJob)));
    QVERIFY(!outputOf(davJob).contains(QStringLiteral("ETA")));

    // (3) an option the serve does not know: rclone's own answer
    w.startServe(withOptions(base, {"--no-such-option"}));
    QTRY_VERIFY2_WITH_TIMEOUT(
        watch.seen.join('|').contains(
            QStringLiteral("unknown parameters: no_such_option")),
        qPrintable(watch.seen.join('|')), 10000);
    QCOMPARE(serveJobs(w).size(), 2);

    // (4) -vv: the backend logs at DEBUG while this serve runs, and the
    // serve shows its DEBUG lines
    w.startServe(withOptions(base, {"-vv"}));
    QTRY_COMPARE_WITH_TIMEOUT(serveJobs(w).size(), 3, 10000);
    ServeJobWidget *debugJob = serveJobs(w).first();
    QCOMPARE(backendLogLevel(), QStringLiteral("DEBUG"));
    QTRY_VERIFY2_WITH_TIMEOUT(
        outputOf(debugJob).contains(QStringLiteral("DEBUG : ")),
        qPrintable(outputOf(debugJob)), 5000);
    // the rc calls are never a serve's (their parameters hold credentials)
    for (ServeJobWidget *s : serveJobs(w)) {
      QVERIFY2(!outputOf(s).contains(QStringLiteral("rc: \"")),
               qPrintable(outputOf(s)));
    }
    debugJob->findChild<QToolButton *>(QStringLiteral("cancel"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(debugJob->state(), ServeJobWidget::State::Finished,
                              10000);
    QTRY_COMPARE_WITH_TIMEOUT(backendLogLevel(), QStringLiteral("INFO"), 5000);

    // (5) the stats stop with the serve
    httpJob->findChild<QToolButton *>(QStringLiteral("cancel"))->click();
    QTRY_COMPARE_WITH_TIMEOUT(httpJob->state(), ServeJobWidget::State::Finished,
                              10000);
    const QString ended = outputOf(httpJob);
    QTest::qWait(2500);
    QCOMPARE(outputOf(httpJob), ended);

    global.daemon->stop();
    QTRY_COMPARE_WITH_TIMEOUT(davJob->state(), ServeJobWidget::State::Finished,
                              10000);
    QCOMPARE(watch.seen.size(), 1);
  }
};

QTEST_MAIN(TestE2eServeOptions)
#include "tst_e2e_serve_options.moc"
