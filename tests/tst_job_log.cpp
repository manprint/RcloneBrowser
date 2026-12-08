#include <QtTest>

#include "job_log.h"

class TestJobLog : public QObject {
  Q_OBJECT

private slots:
  // T_LOG_NAME: date, kind and a cleaned name; a taken name gets a counter.
  void T_LOG_NAME() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QDateTime start(QDate(2026, 12, 8), QTime(18, 5, 9));

    const QString first = newJobLogPath(dir.path(), QStringLiteral("transfer"),
                                        QStringLiteral("Copy  a/b: c*?.txt"),
                                        start);
    QCOMPARE(QFileInfo(first).fileName(),
             QStringLiteral("20261208-180509-transfer-Copy_a_b_c_.txt.log"));
    QCOMPARE(QFileInfo(first).absolutePath(), QDir(dir.path()).absolutePath());

    QFile f(first);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    const QString second = newJobLogPath(dir.path(), QStringLiteral("transfer"),
                                         QStringLiteral("Copy  a/b: c*?.txt"),
                                         start);
    QCOMPARE(QFileInfo(second).fileName(),
             QStringLiteral("20261208-180509-transfer-Copy_a_b_c_.txt-2.log"));

    // nothing usable in the name: no trailing separator
    QCOMPARE(QFileInfo(newJobLogPath(dir.path(), QStringLiteral("mount"),
                                     QStringLiteral("../::"), start))
                 .fileName(),
             QStringLiteral("20261208-180509-mount.log"));

    // non-ASCII letters are replaced, and the name is cut to 60 characters
    const QString longName =
        QStringLiteral("caff\u00e8 ") + QString(100, QLatin1Char('x'));
    const QString cut = QFileInfo(newJobLogPath(dir.path(),
                                                QStringLiteral("transfer"),
                                                longName, start))
                            .fileName();
    QVERIFY(cut.startsWith(QStringLiteral("20261208-180509-transfer-caff_x")));
    QCOMPARE(cut.size(), QStringLiteral("20261208-180509-transfer-").size() +
                             60 + QStringLiteral(".log").size());
  }

  // T_LOG_PRUNE: only "*.log" files older than the limit go.
  void T_LOG_PRUNE() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QDateTime now = QDateTime::currentDateTime();

    auto make = [&](const QString &name, int ageDays) {
      QFile f(QDir(dir.path()).filePath(name));
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write("x");
      // the buffered write would otherwise set the time again on close()
      QVERIFY(f.flush());
      QVERIFY(f.setFileTime(now.addDays(-ageDays),
                            QFileDevice::FileModificationTime));
      f.close();
    };
    make(QStringLiteral("old.log"), 40);
    make(QStringLiteral("new.log"), 5);
    make(QStringLiteral("old.txt"), 40);

    QCOMPARE(pruneJobLogs(dir.path(), 0, now), 0);
    QCOMPARE(pruneJobLogs(dir.path(), -1, now), 0);
    QCOMPARE(pruneJobLogs(dir.path(), 30, now), 1);
    QVERIFY(!QFileInfo::exists(QDir(dir.path()).filePath("old.log")));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath("new.log")));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath("old.txt")));
    QCOMPARE(pruneJobLogs(QDir(dir.path()).filePath("missing"), 30, now), 0);
  }

  void T_LOG_TRAILER() {
    QCOMPARE(jobLogTrailer(QStringLiteral("Finished"),
                           QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5))),
             QStringLiteral("# Finished at 2026-01-02T03:04:05"));
  }
};

QTEST_GUILESS_MAIN(TestJobLog)
#include "tst_job_log.moc"
