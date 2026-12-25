#include <QtTest>

#include "sleep_inhibitor.h"

// SleepInhibitor with a script in place of systemd-inhibit: it writes its
// arguments and then runs the command it was given, as the real one does.
class TestSleepInhibitor : public QObject {
  Q_OBJECT

  QTemporaryDir mDir;

  QString path(const QString &name) const {
    return QDir(mDir.path()).filePath(name);
  }

  QByteArray read(const QString &name) const {
    QFile f(path(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
  }

private slots:
  void init() {
    QVERIFY(mDir.isValid());
    QFile::remove(path("started"));
    QFile::remove(path("ended"));
    QFile f(path("inhibit"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QStringLiteral("#!/bin/sh\n"
                           "echo \"$@\" >> '%1'\n"
                           "for last; do :; done\n"
                           "\"$last\"\n"
                           "echo end >> '%2'\n")
                .arg(path("started"), path("ended"))
                .toUtf8());
    f.close();
    QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                             QFile::ExeOwner));
  }

  void T_SLEEP_START_STOP() {
    SleepInhibitor inhibitor(path("inhibit"));
    QVERIFY(!inhibitor.isHeld());
    inhibitor.start();
    inhibitor.start(); // held already
    QVERIFY(inhibitor.isHeld());
    QTRY_COMPARE_WITH_TIMEOUT(read("started").count('\n'), 1, 5000);
    QVERIFY(read("started").contains("--what=idle:sleep"));
    QVERIFY(read("started").contains("--mode=block"));
    QTest::qWait(100);
    QVERIFY(!QFile::exists(path("ended")));

    inhibitor.stop();
    QVERIFY(!inhibitor.isHeld());
    inhibitor.stop();
    // a transfer started at once gets a lock of its own
    inhibitor.start();
    QVERIFY(inhibitor.isHeld());
    QTRY_COMPARE_WITH_TIMEOUT(read("started").count('\n'), 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(read("ended").count('\n'), 1, 5000);
  }

  // the end of the app ends the lock
  void T_SLEEP_DESTROYED() {
    {
      SleepInhibitor inhibitor(path("inhibit"));
      inhibitor.start();
      QTRY_COMPARE_WITH_TIMEOUT(read("started").count('\n'), 1, 5000);
    }
    QTRY_COMPARE_WITH_TIMEOUT(read("ended").count('\n'), 1, 5000);
  }

  // no such program, or one which refuses: nothing is held, and the next
  // transfer tries again
  void T_SLEEP_REFUSED() {
    SleepInhibitor missing(path("no-such-program"));
    missing.start();
    QTRY_VERIFY(!missing.isHeld());

    SleepInhibitor refused(QStringLiteral("/bin/false"));
    refused.start();
    QTRY_VERIFY(!refused.isHeld());
    QTest::qWait(50);
    refused.start();
    QTRY_VERIFY(!refused.isHeld());
  }
};

QTEST_MAIN(TestSleepInhibitor)
#include "tst_sleep_inhibitor.moc"
