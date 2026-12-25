#include <QtTest>
#include <QtWidgets>

#include "rb_test_support.h"
#include "serve_job_widget.h"
#include "serve_manager.h"

namespace {

ServeEntry httpEntry() {
  ServeEntry e;
  e.id = "http-1";
  e.addr = "127.0.0.1:4000";
  e.type = "http";
  e.fs = "loc:/w";
  return e;
}

ServeParams httpParams() {
  ServeParams p;
  p.type = "http";
  p.fs = "loc:/w";
  return p;
}

template <class T> T *child(QWidget &w, const char *name) {
  T *c = w.findChild<T *>(name);
  Q_ASSERT(c);
  return c;
}

} // namespace

class TestServeJobWidget : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  void T_SJW_STATE() {
    ServeJobWidget w(httpEntry(), "http", httpParams());
    w.show();
    auto *url = child<QLineEdit>(w, "url");
    auto *info = child<QLineEdit>(w, "info");
    auto *cancel = child<QToolButton>(w, "cancel");
    auto *message = child<QLabel>(w, "message");
    QSignalSpy stop(&w, &ServeJobWidget::stopRequested);
    QSignalSpy fin(&w, &ServeJobWidget::finished);
    QSignalSpy closed(&w, &ServeJobWidget::closed);

    QCOMPARE(w.state(), ServeJobWidget::State::Serving);
    QVERIFY(w.isRunning);
    QCOMPARE(w.getStatus(), QString("0_zserve_serving"));
    QCOMPARE(url->text(), QString("http://127.0.0.1:4000/"));
    QCOMPARE(info->text(), QString("http loc:/w"));
    QVERIFY(cancel->isEnabled());
    QCOMPARE(cancel->toolTip(), QString("Stop"));
    QVERIFY(message->isHidden());

    cancel->click();
    QCOMPARE(stop.count(), 1);
    QCOMPARE(stop.at(0).at(0).toString(), QString("http-1"));
    QVERIFY(!cancel->isEnabled());
    QCOMPARE(child<QToolButton>(w, "showDetails")->text(),
             QString("  Stopping"));
    // a second request while stopping is ignored
    w.cancel();
    QCOMPARE(stop.count(), 1);
    // listed again after the request: the stop failed, Stop works again
    w.markRunning(httpEntry());
    QVERIFY(cancel->isEnabled());
    QCOMPARE(child<QToolButton>(w, "showDetails")->text(), QString("  Serving"));
    cancel->click();
    QCOMPARE(stop.count(), 2);

    w.markFinished("Stopped");
    QCOMPARE(fin.count(), 1);
    QCOMPARE(w.state(), ServeJobWidget::State::Finished);
    QCOMPARE(w.getStatus(), QString("1_zserve_finished"));
    QVERIFY(!w.isRunning);
    QVERIFY(cancel->isEnabled());
    QCOMPARE(cancel->toolTip(), QString("Close"));
    QVERIFY(message->isVisible());
    QCOMPARE(message->text(), QString("Stopped"));
    QCOMPARE(child<QToolButton>(w, "showDetails")->text(),
             QString("  Finished"));

    w.markFinished("again");
    QCOMPARE(fin.count(), 1);
    QCOMPARE(message->text(), QString("Stopped"));

    cancel->click();
    QCOMPARE(closed.count(), 1);
    QCOMPARE(stop.count(), 2);
  }

  // T-SJW-UPLOADS: the files its cache still has to upload are shown, and Stop
  // asks before it ends such a serve.
  void T_SJW_UPLOADS() {
    ServeParams p = httpParams();
    p.type = "webdav";
    ServeEntry e = httpEntry();
    e.type = "webdav";
    ServeJobWidget w(e, "webdav", p);
    w.show();
    w.announceServing();
    auto *timer = child<QTimer>(w, "uploadsTimer");
    auto *message = child<QLabel>(w, "message");
    auto *cancel = child<QToolButton>(w, "cancel");
    QSignalSpy asked(&w, &ServeJobWidget::uploadsRequested);
    QSignalSpy stop(&w, &ServeJobWidget::stopRequested);
    QVERIFY(timer->isActive());
    timer->start(10);
    QTRY_VERIFY(asked.count() > 0);
    timer->stop();

    QCOMPARE(w.pendingUploads(), 0);
    w.setPendingUploads(3);
    QCOMPARE(w.pendingUploads(), 3);
    QVERIFY(message->isVisible());
    QCOMPARE(message->text(), QString("3 file(s) still to upload"));

    auto answer = [](QMessageBox::StandardButton b, QString *text) {
      QTimer::singleShot(0, qApp, [b, text]() {
        auto *box = qobject_cast<QMessageBox *>(qApp->activeModalWidget());
        QVERIFY(box);
        *text = box->text();
        box->button(b)->click();
      });
    };
    QString text;
    answer(QMessageBox::No, &text);
    cancel->click();
    QVERIFY2(text.startsWith("3 file(s) written to this serve"),
             qPrintable(text));
    QCOMPARE(stop.count(), 0);
    answer(QMessageBox::Yes, &text);
    cancel->click();
    QCOMPARE(stop.count(), 1);

    // the end clears it: Close asks nothing
    w.markFinished("Stopped");
    QCOMPARE(w.pendingUploads(), 0);
    QCOMPARE(message->text(), QString("Stopped"));
    QSignalSpy closed(&w, &ServeJobWidget::closed);
    cancel->click();
    QCOMPARE(closed.count(), 1);

    // a read-only serve has nothing to upload
    p.readOnly = true;
    ServeJobWidget ro(e, "webdav", p);
    ro.announceServing();
    QVERIFY(!child<QTimer>(ro, "uploadsTimer")->isActive());
  }

  void T_SJW_RESTART() {
    ServeJobWidget w(httpEntry(), "http", httpParams());
    w.show();
    auto *restart = child<QToolButton>(w, "restart");
    auto *cancel = child<QToolButton>(w, "cancel");
    auto *url = child<QLineEdit>(w, "url");
    auto *message = child<QLabel>(w, "message");
    QSignalSpy fin(&w, &ServeJobWidget::finished);
    QSignalSpy again(&w, &ServeJobWidget::restartRequested);

    // a running serve cannot be restarted
    QVERIFY(restart->isVisible());
    QVERIFY(!restart->isEnabled());

    w.markFinished("Stopped");
    QVERIFY(restart->isVisible());
    QVERIFY(restart->isEnabled());
    restart->click();
    QCOMPARE(again.count(), 1);

    w.markStarting();
    QCOMPARE(w.state(), ServeJobWidget::State::Starting);
    QVERIFY(w.isRunning);
    QCOMPARE(w.getStatus(), QString("0_zserve_starting"));
    QCOMPARE(w.serveId(), QString(""));
    QVERIFY(!restart->isEnabled());
    QVERIFY(!cancel->isEnabled());
    QVERIFY(message->isHidden());

    ServeEntry e2 = httpEntry();
    e2.id = "http-2";
    e2.addr = "127.0.0.1:4001";
    w.markRunning(e2);
    QCOMPARE(w.state(), ServeJobWidget::State::Serving);
    QCOMPARE(w.getStatus(), QString("0_zserve_serving"));
    QCOMPARE(url->text(), QString("http://127.0.0.1:4001/"));
    QCOMPARE(w.serveId(), QString("http-2"));
    QVERIFY(cancel->isEnabled());
    QCOMPARE(fin.count(), 1);

    // the same serve listed again: no change, no signal
    w.markRunning(e2);
    QCOMPARE(fin.count(), 1);

    w.markFinished("Stopped");
    QCOMPARE(fin.count(), 2);
    w.markStarting();
    w.markStartFailed("port in use");
    QCOMPARE(fin.count(), 3);
    QCOMPARE(w.state(), ServeJobWidget::State::Error);
    QCOMPARE(w.getStatus(), QString("1_zserve_error"));
    QVERIFY(!w.isRunning);
    QCOMPARE(message->text(), QString("port in use"));
    QCOMPARE(message->textFormat(), Qt::PlainText);
    QVERIFY(restart->isEnabled());
    QVERIFY(cancel->isEnabled());

    // transitions out of place are no-ops
    w.markStartFailed("x");
    w.markFinished("x");
    w.markRunning(e2);
    QCOMPARE(w.state(), ServeJobWidget::State::Error);
    QCOMPARE(fin.count(), 3);
  }

  void T_SJW_ADOPTED() {
    ServeJobWidget w(httpEntry(), "http", ServeParams());
    w.show();
    auto *restart = child<QToolButton>(w, "restart");
    QVERIFY(!w.canRestart());
    QVERIFY(restart->isHidden());

    w.markFinished("Stopped");
    QCOMPARE(w.state(), ServeJobWidget::State::Finished);
    QVERIFY(restart->isHidden());
    w.markStarting();
    QCOMPARE(w.state(), ServeJobWidget::State::Finished);
    QVERIFY(!w.isRunning);

    w.adoptParams(httpParams(), "http");
    QVERIFY(w.canRestart());
    QVERIFY(restart->isVisible());
    QVERIFY(restart->isEnabled());
    QCOMPARE(w.params().type, QString("http"));
  }

  void T_SJW_BUTTONS() {
    for (const QString t : {"http", "webdav", "webdav-webui"}) {
      ServeEntry e = httpEntry();
      e.type = t == "webdav-webui" ? "webdav" : t;
      ServeJobWidget w(e, t, httpParams());
      w.show();
      QVERIFY2(child<QToolButton>(w, "openBrowser")->isVisible(),
               qPrintable(t));
    }
    {
      ServeEntry e = httpEntry();
      e.type = "sftp";
      ServeJobWidget w(e, "sftp", httpParams());
      w.show();
      QVERIFY(child<QToolButton>(w, "openBrowser")->isHidden());
    }

    ServeEntry e;
    e.id = "webdav-9";
    e.addr = "[::]:4321";
    e.type = "webdav";
    e.fs = "r:a b";
    ServeParams p;
    p.type = "webdav";
    ServeJobWidget w(e, "webdav", p);
    w.show();
    QSignalSpy open(&w, &ServeJobWidget::openUrlRequested);
    child<QToolButton>(w, "openBrowser")->click();
    QCOMPARE(open.count(), 1);
    QCOMPARE(open.at(0).at(0).toUrl(), QUrl("http://127.0.0.1:4321/"));

    child<QToolButton>(w, "copyUrl")->click();
    QCOMPARE(QGuiApplication::clipboard()->text(),
             QString("http://[::]:4321/"));

    const QStringList expect{"webdav", "r:a b", "http://[::]:4321/"};
    QCOMPARE(w.filterFields(), expect);

    // the details panel follows the toggle
    auto *details = child<QWidget>(w, "details");
    QVERIFY(details->isHidden());
    child<QToolButton>(w, "showDetails")->click();
    QVERIFY(details->isVisible());
    QCOMPARE(child<QLineEdit>(w, "url")->text(), QString("http://[::]:4321/"));
    QCOMPARE(child<QLineEdit>(w, "address")->text(), QString("[::]:4321"));
  }

  // T-SJW-OUTPUT: "Show Output" shows the serve's lines of the daemon's log in
  // rclone's text form and Rclone Browser's own lines (stop, end), with the
  // serve's password masked; the Started/Finished line is rich text.
  void T_SJW_OUTPUT() {
    ServeParams p = httpParams();
    p.user = "someone";
    p.pass = "pw-SECRET-77";
    ServeJobWidget w(httpEntry(), "http", p);
    w.show();
    auto *showOutput = child<QToolButton>(w, "showOutput");
    auto *output = child<QPlainTextEdit>(w, "output");
    child<QToolButton>(w, "showDetails")->click();
    QVERIFY(showOutput->isVisible());
    QVERIFY(output->isHidden());
    showOutput->click();
    QVERIFY(output->isVisible());

    const ServeLogTarget t = w.logTarget();
    QCOMPARE(t.id, QString("http-1"));
    QCOMPARE(t.type, QString("http"));
    QCOMPARE(t.addr, QString("127.0.0.1:4000"));

    const RcloneLogEvent get = parseRcloneLogLine(
        R"({"time":"2026-12-08T21:00:00+01:00","level":"info",)"
        R"("msg":"GET from 127.0.0.1:50000 pw-SECRET-77",)"
        R"("source":"http/http.go:300","object":"/a.txt"})");
    w.appendRcloneLog(get);
    const QString text = output->toPlainText();
    QVERIFY2(text.contains("INFO  : /a.txt: GET from 127.0.0.1:50000 ***"),
             qPrintable(text));
    QVERIFY(!text.contains("pw-SECRET-77"));

    child<QToolButton>(w, "cancel")->click();
    QVERIFY(output->toPlainText().contains("Stop requested"));
    w.markFinished("Stopped");
    QVERIFY(output->toPlainText().endsWith("Stopped"));
    QCOMPARE(child<QLabel>(w, "le_StartFinishInfo")->textFormat(),
             Qt::RichText);

    // a restart waits for its new address: the old one is no target
    w.markStarting();
    QVERIFY(output->toPlainText().contains("Restarting http loc:/w"));
    QVERIFY(w.logTarget().id.isEmpty());
    QVERIFY(w.logTarget().addr.isEmpty());
    QCOMPARE(w.logTarget().type, QString("http"));
    w.markStartFailed("could not start serve");
    QVERIFY(output->toPlainText().endsWith("Start failed: could not start serve"));
  }

  // T-SJW-OPTIONS: the serve options in the details, the log level filters
  // rclone's lines (never the widget's own), the options not used are named,
  // and --stats gives a stats line per answer after the baseline, until the
  // serve ends.
  void T_SJW_OPTIONS() {
    ServeParams p = httpParams();
    p.optionTokens = {"--stats", "2s", "--stats-one-line", "--log-level",
                      "NOTICE", "--log-file", "x.log", "--dir-cache-time",
                      "1m"};
    p.options = parseServeOptions(p.optionTokens);
    QVERIFY(p.options.error.isEmpty());
    ServeJobWidget w(httpEntry(), "http", p);
    auto *output = child<QPlainTextEdit>(w, "output");
    auto *timer = child<QTimer>(w, "statsTimer");
    QCOMPARE(child<QLineEdit>(w, "options")->text(),
             QString("--stats 2s --stats-one-line --log-level NOTICE "
                     "--log-file x.log --dir-cache-time 1m"));

    QSignalSpy stats(&w, &ServeJobWidget::statsRequested);
    QVERIFY(!timer->isActive());
    w.announceServing();
    QCOMPARE(stats.count(), 1);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 2000);
    QVERIFY2(output->toPlainText().contains(
                 "Options not used (the backend's log is shared by every "
                 "serve): --log-file x.log"),
             qPrintable(output->toPlainText()));

    // NOTICE: an INFO request line is not written, a NOTICE one is
    auto event = [](const QString &level, const QString &msg) {
      return parseRcloneLogLine(
          QJsonDocument(QJsonObject{{"time", "2026-12-08T21:00:00+01:00"},
                                    {"level", level},
                                    {"msg", msg},
                                    {"source", "http/http.go:1"}})
              .toJson(QJsonDocument::Compact));
    };
    w.appendRcloneLog(event("info", "GET from 127.0.0.1:1"));
    w.appendRcloneLog(event("notice", "HTTP Server started"));
    w.appendRcloneLog(event("error", "broken pipe"));
    QVERIFY(!output->toPlainText().contains("GET from"));
    QVERIFY(output->toPlainText().contains("NOTICE: HTTP Server started"));
    QVERIFY(output->toPlainText().contains("ERROR : broken pipe"));

    // the stats are INFO by default: hidden at NOTICE, as rclone does
    RcloneStats base;
    base.bytes = 1000;
    base.totalBytes = 1000;
    w.appendStats(base);
    RcloneStats later = base;
    later.bytes = 1002;
    later.totalBytes = 1002;
    w.appendStats(later);
    QVERIFY(!output->toPlainText().contains("ETA"));

    // at INFO the line shows the traffic since the baseline
    p.options = parseServeOptions({"--stats", "1s", "--stats-one-line"});
    p.options.output.logLevel = RcloneLogLevel::Info;
    ServeJobWidget info(httpEntry(), "http", p);
    auto *infoOut = child<QPlainTextEdit>(info, "output");
    QSignalSpy infoStats(&info, &ServeJobWidget::statsRequested);
    info.announceServing();
    QCOMPARE(infoStats.count(), 1);
    info.appendStats(base);
    QVERIFY(!infoOut->toPlainText().contains("ETA"));
    info.appendStats(later);
    QVERIFY2(infoOut->toPlainText().contains(
                 "INFO  :           2 B / 2 B, 100%, 0 B/s, ETA -"),
             qPrintable(infoOut->toPlainText()));
    // an idle serve does not repeat the line at every interval
    const int busy = infoOut->blockCount();
    info.appendStats(later);
    info.appendStats(later);
    QCOMPARE(infoOut->blockCount(), busy);
    later.bytes = 1003;
    later.totalBytes = 1003;
    info.appendStats(later);
    QCOMPARE(infoOut->blockCount(), busy + 1);
    // counters below the baseline (a reset): a new baseline, no line
    const int lines = infoOut->blockCount();
    info.appendStats(RcloneStats());
    QCOMPARE(infoOut->blockCount(), lines);
    QTRY_VERIFY_WITH_TIMEOUT(infoStats.count() >= 2, 3000);

    // the end stops the stats
    info.markFinished("Stopped");
    QVERIFY(!child<QTimer>(info, "statsTimer")->isActive());
    info.appendStats(later);
    QVERIFY(infoOut->toPlainText().endsWith("Stopped"));

    // a serve without options shows what the backend logs, without stats
    ServeJobWidget plain(httpEntry(), "http", httpParams());
    QSignalSpy plainStats(&plain, &ServeJobWidget::statsRequested);
    plain.announceServing();
    QCOMPARE(plainStats.count(), 0);
    QVERIFY(!child<QTimer>(plain, "statsTimer")->isActive());
    plain.appendRcloneLog(event("info", "GET from 127.0.0.1:1"));
    QVERIFY(child<QPlainTextEdit>(plain, "output")->toPlainText().contains(
        "GET from"));
    QCOMPARE(child<QLineEdit>(plain, "options")->text(), QString());
  }
};

QTEST_MAIN(TestServeJobWidget)
#include "tst_serve_job_widget.moc"
