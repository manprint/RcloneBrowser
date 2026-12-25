#include <QtTest>
#include <QtWidgets>

#include <memory>

#include "delete_progress_dialog.h"
#include "global.h"
#include "icon_cache.h"
#include "mount_widget.h"
#include "preferences_dialog.h"
#include "rb_test_support.h"
#include "remote_widget.h"
#include "utils.h"

// A widget closed while a process of its own still runs: ~QWidget deletes the
// process, whose destructor waits for it and emits finished(). The handlers
// must not run then, as the widget's members are gone already (a crash, now
// and then: certain only under AddressSanitizer).
class TestCloseWhileRunning : public QObject {
  Q_OBJECT

  QTemporaryDir mDir;

  static bool running(const QObject *owner) {
    const auto processes =
        owner->findChildren<QProcess *>(Qt::FindDirectChildrenOnly);
    for (const QProcess *p : processes) {
      if (p->state() == QProcess::Running) {
        return true;
      }
    }
    return false;
  }

private slots:
  void initTestCase() {
    rbInitTestEnvironment();
    QVERIFY(mDir.isValid());
    // an rclone that tells the features of a backend after a moment and never
    // answers anything else
    const QString slow = mDir.filePath("rclone");
    QFile f(slow);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("#!/bin/sh\n"
            "if [ \"$1\" = backend ]; then\n"
            "  sleep 0.3\n"
            "  echo '{\"Name\":\"loc\",\"Features\":{\"About\":true}}'\n"
            "  exit 0\n"
            "fi\n"
            "exec sleep 30\n");
    f.close();
    QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                             QFile::ExeOwner));
    SetRclone(slow);
  }

  // a remote tab that still asks what the backend can do: the answer is there
  // but not read yet
  void T_CLOSE_REMOTE_TAB() {
    IconCache icons;
    auto w = std::make_unique<RemoteWidget>(&icons, "loc", "local");
    QTRY_VERIFY(running(w.get()));
    QThread::msleep(700);
    w.reset();
  }

  // the preferences while "Test" runs
  void T_CLOSE_PREFERENCES() {
    auto dlg = std::make_unique<PreferencesDialog>();
    dlg->findChild<QLineEdit *>("rclone")->setText(mDir.filePath("rclone"));
    dlg->findChild<QPushButton *>("testRclone")->click();
    QTRY_VERIFY(running(dlg.get()));
    dlg.reset();
  }

  // a mount whose post-mount script runs
  void T_CLOSE_MOUNT() {
    const QString script = mDir.filePath("script");
    QFile f(script);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("#!/bin/sh\nexec sleep 30\n");
    f.close();
    QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                             QFile::ExeOwner));
    QProcess mount;
    mount.setProcessChannelMode(QProcess::MergedChannels);
    auto w = std::make_unique<MountWidget>(
        &mount, "loc:a", mDir.path(),
        QStringList{"mount", "loc:a", mDir.path()}, script, "u", "");
    mount.start("/bin/sh", {"-c", "echo 'NOTICE: Serving remote control on "
                              "http://127.0.0.1:5572/' >&2; exec sleep 30"});
    QVERIFY(mount.waitForStarted());
    w->showMounted();
    QTRY_VERIFY(running(w.get()));
    w.reset();
    mount.kill();
    QVERIFY(mount.waitForFinished());
  }

  // the delete window; its processes are counted among the listings
  void T_CLOSE_DELETE() {
    const int before = global.rcloneLsProcessCount;
    auto dlg = std::make_unique<DeleteProgressDialog>(
        QList<QStringList>{{"purge", "loc:a"}, {"purge", "loc:b"}});
    QTRY_VERIFY(running(dlg.get()));
    QTRY_VERIFY(global.rcloneLsProcessCount > before);
    dlg.reset();
    QCOMPARE(global.rcloneLsProcessCount, before);
  }
};

QTEST_MAIN(TestCloseWhileRunning)
#include "tst_close_while_running.moc"
