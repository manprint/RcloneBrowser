#include <QtTest>
#include <QtWidgets>

#include "rb_test_support.h"
#include "stream_widget.h"

class TestE2eStream : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    rbInitTestEnvironment();
    QVERIFY2(!rbRclone().isEmpty(), "RB_TEST_RCLONE is not set");
  }

  // T-E2E-STREAM-STDERR: what rclone says while it streams (here: the file is
  // missing) shows up in the stream's output. rclone was started WriteOnly
  // and its stderr was never read, so the output stayed empty.
  void T_E2E_STREAM_STDERR() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString missing = QDir(dir.path()).filePath(QStringLiteral("nope.mp4"));

    QObject holder;
    auto *player = new QProcess(&holder);
    auto *rclone = new QProcess(); // StreamWidget deletes it when it ends
    QPointer<QProcess> rcloneAlive(rclone);
    rclone->setStandardOutputProcess(player);

    const QStringList args{QStringLiteral("cat"), missing};
    StreamWidget w(rclone, player, missing, QStringLiteral("cat"), args);
    QSignalSpy spy(&w, &StreamWidget::finished);

    // what MainWindow::addStream does: the player first, then rclone
    player->start(QStringLiteral("cat"), QStringList(), QIODevice::ReadOnly);
    QVERIFY(player->waitForStarted(5000));
    w.startRclone(rbRclone(), args);

    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 30000);
    QCOMPARE(w.getStatus(), QStringLiteral("2_stream_error"));
    auto *output = w.findChild<QPlainTextEdit *>(QStringLiteral("output"));
    QVERIFY(output);
    const QString text = output->toPlainText();
    QVERIFY2(text.contains(QStringLiteral("not found"), Qt::CaseInsensitive),
             qPrintable(text));

    auto *info = w.findChild<QLabel *>(QStringLiteral("le_StartFinishInfo"));
    QVERIFY(info);
    QVERIFY2(info->text().contains(
                 QStringLiteral("<span style=\"color:red;\">Finished:")),
             qPrintable(info->text()));

    QTRY_VERIFY_WITH_TIMEOUT(rcloneAlive.isNull(), 5000);
    player->kill();
    player->waitForFinished(5000);
  }
};

QTEST_MAIN(TestE2eStream)
#include "tst_e2e_stream.moc"
