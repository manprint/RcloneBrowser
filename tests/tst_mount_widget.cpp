#include <QtTest>
#include <QtWidgets>

#include "mount_widget.h"
#include "rb_test_support.h"

class TestMountWidget : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  // An unmount program which cannot be started (neither fusermount nor
  // fusermount3 installed) is a failed unmount: the mount is not left
  // "Unmounting" with its button disabled, and quitting does not wait for it.
  void T_MOUNT_UNMOUNT_NOT_STARTED() {
    QObject holder;
    auto *proc = new QProcess(&holder); // never started: the mount "runs"
    MountWidget widget(proc, QStringLiteral("remote:"),
                       QStringLiteral("/nonexistent/rb-mount"),
                       {QStringLiteral("mount")}, QString(),
                       QStringLiteral("uid"), QString());
    auto *cancel = widget.findChild<QToolButton *>(QStringLiteral("cancel"));
    QVERIFY(cancel);
    QVERIFY(widget.isRunning);
    widget.showMounted();

    QTemporaryDir emptyPath;
    QVERIFY(emptyPath.isValid());
    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", emptyPath.path().toUtf8());
    widget.cancel();
    qputenv("PATH", path);

    QTRY_COMPARE(widget.getUnmountingError(), QStringLiteral("-1"));
    QVERIFY(cancel->isEnabled());
    QCOMPARE(widget.getStatus(), QStringLiteral("0_zmount_mounted"));
  }
  // T-MOUNT-SCRIPT-FINISHED: a mount script that exits 0 is "Finished",
  // whatever the icon theme (the dark-icon branch showed it as an error code)
  void T_MOUNT_SCRIPT_FINISHED() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString script = QDir(dir.path()).filePath("after-mount.sh");
    {
      QFile f(script);
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("#!/bin/sh\nexit 0\n");
    }
    QVERIFY(QFile::setPermissions(
        script, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                    QFileDevice::ExeOwner));

    QObject holder;
    auto *proc = new QProcess(&holder);
    MountWidget widget(proc, QStringLiteral("remote:"),
                       QStringLiteral("/nonexistent/rb-mount"),
                       {QStringLiteral("mount")}, script,
                       QStringLiteral("uid"), QString());
    auto *label = widget.findChild<QLabel *>(QStringLiteral("l_script"));
    QVERIFY(label);
    // the script starts once rclone reports its rc address and the folder is
    // mounted
    widget.showMounted();
    proc->start("/bin/sh",
                {"-c", "echo '2026/01/01 00:00:00 NOTICE: Serving remote "
                       "control on http://127.0.0.1:5572/'; exec sleep 30"});
    QVERIFY(proc->waitForStarted(5000));
    QTRY_COMPARE_WITH_TIMEOUT(label->text(), QStringLiteral("Finished"), 10000);
    proc->kill();
    proc->waitForFinished(5000);
  }

  // T-MOUNT-SCRIPT-WAITS: rclone reports its rc address before the folder is
  // mounted: the script waits for the mount, but not for ever.
  void T_MOUNT_SCRIPT_WAITS() {
#if !defined(Q_OS_LINUX)
    QSKIP("the mount state is only known on Linux");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString script = QDir(dir.path()).filePath("after-mount.sh");
    {
      QFile f(script);
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("#!/bin/sh\nexit 0\n");
    }
    QVERIFY(QFile::setPermissions(
        script, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                    QFileDevice::ExeOwner));
    const QStringList fakeMount = {
        "-c", "echo '2026/01/01 00:00:00 NOTICE: Serving remote "
              "control on http://127.0.0.1:5572/'; exec sleep 30"};

    QObject holder;
    for (const bool mounts : {true, false}) {
      auto *proc = new QProcess(&holder);
      MountWidget widget(proc, QStringLiteral("remote:"),
                         QStringLiteral("/nonexistent/rb-mount"),
                         {QStringLiteral("mount")}, script,
                         QStringLiteral("uid"), QString());
      widget.setScriptWaitLimit(mounts ? 60000 : 1500);
      auto *details = widget.findChild<QToolButton *>("showDetails");
      auto *label = widget.findChild<QLabel *>(QStringLiteral("l_script"));
      auto *output = widget.findChild<QPlainTextEdit *>("output");
      QVERIFY(label && details && output);
      QCOMPARE(details->text().trimmed(), QStringLiteral("Mounting"));
      proc->start("/bin/sh", fakeMount);
      QVERIFY(proc->waitForStarted(5000));
      QTRY_VERIFY(output->toPlainText().contains("5572"));
      QTest::qWait(500);
      QVERIFY(label->text() != QStringLiteral("Finished"));
      if (mounts) {
        widget.showMounted();
        QCOMPARE(details->text().trimmed(), QStringLiteral("Mounted"));
      }
      QTRY_COMPARE_WITH_TIMEOUT(label->text(), QStringLiteral("Finished"),
                                10000);
      proc->kill();
      proc->waitForFinished(5000);
    }
  }

  // T-MOUNT-STOP-BEFORE-MOUNTED: Unmount while nothing is mounted yet stops
  // rclone: there is nothing fusermount could unmount.
  void T_MOUNT_STOP_BEFORE_MOUNTED() {
#if !defined(Q_OS_LINUX)
    QSKIP("the mount state is only known on Linux");
#endif
    QObject holder;
    auto *proc = new QProcess(&holder);
    MountWidget widget(proc, QStringLiteral("remote:"),
                       QStringLiteral("/nonexistent/rb-mount"),
                       {QStringLiteral("mount")}, QString(),
                       QStringLiteral("uid"), QString());
    proc->start("/bin/sh", {"-c", "exec sleep 30"});
    QVERIFY(proc->waitForStarted(5000));
    QSignalSpy finished(&widget, &MountWidget::finished);
    widget.cancel();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QVERIFY(!widget.isRunning);
    QCOMPARE(widget.getUnmountingError(), QStringLiteral("0"));
    // the user asked for it: no error
    QCOMPARE(widget.getStatus(), QStringLiteral("1_zmount_finished"));
    auto *remount = widget.findChild<QToolButton *>(QStringLiteral("remount"));
    QVERIFY(remount);
    QVERIFY(!remount->isHidden());
  }

  // T-MOUNT-LOST: only a mount which worked and whose rclone ended by itself
  // counts as lost.
  void T_MOUNT_LOST_data() {
    QTest::addColumn<QString>("command");
    QTest::addColumn<bool>("mounted");
    QTest::addColumn<bool>("replacesLost");
    QTest::addColumn<int>("lost");
    QTest::newRow("error") << "exit 1" << true << false << 1;
    QTest::newRow("killed") << "kill -9 $$" << true << false << 1;
    QTest::newRow("unmounted by another program")
        << "exit 0" << true << false << 0;
    QTest::newRow("SIGTERM as rclone ends on it")
        << "exit 143" << true << false << 0;
    QTest::newRow("never mounted") << "exit 1" << false << false << 0;
    QTest::newRow("never mounted, after a lost one")
        << "exit 1" << false << true << 1;
  }
  void T_MOUNT_LOST() {
#if !defined(Q_OS_LINUX)
    QSKIP("the mount state is only known on Linux");
#endif
    QFETCH(QString, command);
    QFETCH(bool, mounted);
    QFETCH(bool, replacesLost);
    QFETCH(int, lost);
    QObject holder;
    auto *proc = new QProcess(&holder);
    MountWidget widget(proc, QStringLiteral("remote:"),
                       QStringLiteral("/nonexistent/rb-mount"),
                       {QStringLiteral("mount")}, QString(),
                       QStringLiteral("uid"), QString());
    if (mounted) {
      widget.showMounted();
    }
    if (replacesLost) {
      widget.setReplacesLost();
    }
    QSignalSpy finished(&widget, &MountWidget::finished);
    QSignalSpy lostSpy(&widget, &MountWidget::lost);
    proc->start("/bin/sh", {"-c", command});
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QTest::qWait(50);
    QCOMPARE(lostSpy.count(), lost);
  }

  // An rclone the user stops is not lost, whatever its exit code.
  void T_MOUNT_LOST_STOPPED() {
#if !defined(Q_OS_LINUX)
    QSKIP("the mount state is only known on Linux");
#endif
    QObject holder;
    auto *proc = new QProcess(&holder);
    MountWidget widget(proc, QStringLiteral("remote:"),
                       QStringLiteral("/nonexistent/rb-mount"),
                       {QStringLiteral("mount")}, QString(),
                       QStringLiteral("uid"), QString());
    widget.setReplacesLost();
    proc->start("/bin/sh", {"-c", "exec sleep 30"});
    QVERIFY(proc->waitForStarted(5000));
    QSignalSpy finished(&widget, &MountWidget::finished);
    QSignalSpy lostSpy(&widget, &MountWidget::lost);
    widget.cancel();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QCOMPARE(lostSpy.count(), 0);
  }
};

QTEST_MAIN(TestMountWidget)
#include "tst_mount_widget.moc"
