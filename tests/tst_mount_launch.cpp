#include <QtTest>

#include "mount_launch.h"
#include "rb_test_support.h"

class TestMountLaunch : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  // T-MOUNT-ARGV (I-5)
  void T_MOUNT_ARGV() {
    const RcCredentials creds{"rb-user", "secret-pass"};
    QProcessEnvironment base;
    base.insert("KEEP", "1");

    const MountLaunch ml = buildMountLaunch(
        {"mount", "r:", "/m", "--rc", "--rc-addr", "localhost:5600",
         "--rc-user=old", "--rc-pass=old2", "--rc-user", "x",
         "--vfs-cache-mode", "full"},
        base, creds);
    QCOMPARE(ml.args,
             QStringList({"mount", "r:", "/m", "--rc", "--rc-addr",
                          "localhost:5600", "--vfs-cache-mode", "full"}));
    QVERIFY(ml.rcEnabled);
    QCOMPARE(ml.creds.user, creds.user);
    QCOMPARE(ml.creds.pass, creds.pass);
    QCOMPARE(ml.env.value("RCLONE_RC_USER"), creds.user);
    QCOMPARE(ml.env.value("RCLONE_RC_PASS"), creds.pass);
    QCOMPARE(ml.env.value("KEEP"), QString("1"));

    // the value token of "--rc-pass" is dropped as well, and a trailing
    // "--rc-pass" without a value is dropped without reading past the end
    const MountLaunch tail = buildMountLaunch(
        {"mount", "r:", "/m", "--rc", "--rc-pass", "p", "--read-only",
         "--rc-pass"},
        base, creds);
    QCOMPARE(tail.args,
             QStringList({"mount", "r:", "/m", "--rc", "--read-only"}));
    QVERIFY(tail.rcEnabled);

    // similar flags are not credentials
    const MountLaunch other = buildMountLaunch(
        {"--rc", "--rc-addr", "x", "--rc-user-x", "--rc-passwd=1"}, base,
        creds);
    QCOMPARE(other.args,
             QStringList({"--rc", "--rc-addr", "x", "--rc-user-x",
                          "--rc-passwd=1"}));
  }

  // T-MOUNT-NORC
  void T_MOUNT_NORC() {
    const RcCredentials creds{"rb-user", "secret-pass"};
    QProcessEnvironment base;
    base.insert("KEEP", "1");

    const MountLaunch ml = buildMountLaunch(
        {"mount", "r:", "/m", "--rc-user=old", "--vfs-cache-mode", "full"},
        base, creds);
    QVERIFY(!ml.rcEnabled);
    QCOMPARE(ml.args, QStringList({"mount", "r:", "/m", "--vfs-cache-mode",
                                   "full"}));
    QVERIFY(!ml.env.contains("RCLONE_RC_USER"));
    QVERIFY(!ml.env.contains("RCLONE_RC_PASS"));
    QCOMPARE(ml.env.value("KEEP"), QString("1"));
    QCOMPARE(ml.creds.user, creds.user);
  }

  // A FUSE mount is unmounted with fusermount, or with fusermount3 on a
  // system which has only fuse3.
  void T_MOUNT_UNMOUNT_COMMAND_data() {
    QTest::addColumn<QStringList>("installed");
    QTest::addColumn<QStringList>("command");

    QTest::newRow("fuse2 and fuse3")
        << QStringList({"fusermount", "fusermount3"})
        << QStringList({"/usr/bin/fusermount", "-u", "/m n"});
    QTest::newRow("fuse2 only") << QStringList({"fusermount"})
                                << QStringList({"/usr/bin/fusermount", "-u",
                                                "/m n"});
    QTest::newRow("fuse3 only") << QStringList({"fusermount3"})
                                << QStringList({"/usr/bin/fusermount3", "-u",
                                                "/m n"});
    // the start fails and reports that fusermount is missing
    QTest::newRow("neither")
        << QStringList() << QStringList({"fusermount", "-u", "/m n"});
  }

  void T_MOUNT_UNMOUNT_COMMAND() {
    QFETCH(QStringList, installed);
    QFETCH(QStringList, command);
    const auto find = [&installed](const QString &program) {
      return installed.contains(program) ? "/usr/bin/" + program : QString();
    };
    QCOMPARE(fuseUnmountCommand("/m n", find), command);
#if defined(Q_OS_LINUX)
    // the forced one: the same program, lazy
    QStringList lazy = command;
    lazy.insert(2, "-z");
    QCOMPARE(fuseForceUnmountCommand("/m n", find), lazy);
#endif
  }

  // T-MOUNT-DEFAULTS-FIRST: rclone takes the last value of a repeated flag, so
  // the default options come before those of the mount itself.
  void T_MOUNT_DEFAULTS_FIRST() {
    QCOMPARE(withDefaultMountOptions(
                 {"mount", "r:a", "/m", "--vfs-cache-mode", "full"},
                 {"--vfs-cache-mode", "writes", "--allow-other"}),
             QStringList({"mount", "r:a", "/m", "--vfs-cache-mode", "writes",
                          "--allow-other", "--vfs-cache-mode", "full"}));
    QCOMPARE(withDefaultMountOptions({"mount", "r:", "/m"}, {}),
             QStringList({"mount", "r:", "/m"}));
    QCOMPARE(withDefaultMountOptions({"mount", "r:", "/m"}, {"--x"}),
             QStringList({"mount", "r:", "/m", "--x"}));
  }

  void T_MOUNT_POINT_NORMALIZED() {
    QCOMPARE(normalizeMountPoint("  /mnt/a b "), QString("/mnt/a b"));
    QCOMPARE(normalizeMountPoint(""), QString());
#if !defined(Q_OS_WIN)
    QCOMPARE(normalizeMountPoint("~"), QDir::homePath());
    QCOMPARE(normalizeMountPoint(" ~/m"), QDir::homePath() + "/m");
    QCOMPARE(normalizeMountPoint("~other/m"), QString("~other/m"));
    QCOMPARE(normalizeMountPoint("/a/~/m"), QString("/a/~/m"));
#endif
  }

  void T_MOUNT_FIXED_RC_URL_data() {
    QTest::addColumn<QStringList>("args");
    QTest::addColumn<QString>("url");
    QTest::newRow("none") << QStringList({"mount", "r:", "/m"}) << "";
    QTest::newRow("two tokens") << QStringList({"--rc-addr", "localhost:5572"})
                                << "http://localhost:5572/";
    QTest::newRow("equals") << QStringList({"--rc-addr=127.0.0.1:80"})
                            << "http://127.0.0.1:80/";
    QTest::newRow("no host") << QStringList({"--rc-addr", ":5572"})
                             << "http://127.0.0.1:5572/";
    QTest::newRow("ipv6") << QStringList({"--rc-addr=[::1]:5572"})
                          << "http://[::1]:5572/";
    QTest::newRow("last wins")
        << QStringList({"--rc-addr=:1111", "--rc-addr", ":2222"})
        << "http://127.0.0.1:2222/";
    QTest::newRow("random port") << QStringList({"--rc-addr=localhost:0"})
                                 << "";
    QTest::newRow("too high") << QStringList({"--rc-addr=:70000"}) << "";
    QTest::newRow("tls") << QStringList({"--rc-addr=:5572", "--rc-cert", "c"})
                         << "";
    QTest::newRow("socket") << QStringList({"--rc-addr=unix:///tmp/s"}) << "";
  }

  void T_MOUNT_FIXED_RC_URL() {
    QFETCH(QStringList, args);
    QFETCH(QString, url);
    QCOMPARE(fixedRcUrl(args).toString(), url);
  }

  void T_MOUNT_INFO() {
    const QByteArray info =
        "22 1 8:1 / / rw,relatime shared:1 - ext4 /dev/sda1 rw\n"
        "36 22 0:52 / /mnt/a\\040b rw,nosuid - fuse.rclone r: rw\n"
        "37 22 0:53 / /mnt/a\\040b rw,nosuid - fuse.rclone s: rw\n"
        "38 22 0:54 / /mnt/x rw - tmpfs /mnt/y rw\n";
    QCOMPARE(countMountInfoEntries(info, "/mnt/a b"), 2);
    QCOMPARE(countMountInfoEntries(info, "/mnt/x"), 1);
    QCOMPARE(countMountInfoEntries(info, "/mnt/y"), 0);
    QCOMPARE(countMountInfoEntries(info, "/mnt"), 0);
    QCOMPARE(countMountInfoEntries(QByteArray(), "/"), 0);
#if defined(Q_OS_LINUX)
    QVERIFY(mountsAt("/") >= 1);
    QCOMPARE(mountsAt("/nonexistent/rb"), 0);
#endif
  }

  void T_VFS_UPLOADS() {
    const VfsUploads none = parseVfsUploads(QJsonObject{{"fs", "r:"}});
    QVERIFY(!none.hasCache);
    QCOMPARE(none.pending(), 0);
    const VfsUploads some = parseVfsUploads(
        QJsonObject{{"diskCache", QJsonObject{{"uploadsInProgress", 2},
                                              {"uploadsQueued", 5}}}});
    QVERIFY(some.hasCache);
    QCOMPARE(some.pending(), 7);
  }
};

QTEST_GUILESS_MAIN(TestMountLaunch)
#include "tst_mount_launch.moc"
