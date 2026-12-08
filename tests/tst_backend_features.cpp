#include <QtTest>

#include "backend_features.h"
#include "rb_test_support.h"

class TestBackendFeatures : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  // T_FEAT_PARSE: the flags of `rclone backend features` (the shape of
  // rclone 1.75/1.76, shortened) and its hashes.
  void T_FEAT_PARSE() {
    const auto local = parseBackendFeatures(R"({
      "Name": "local", "Root": "/tmp", "String": "Local file system at /tmp",
      "Precision": 1, "Hashes": ["md5", "sha1", "whirlpool"],
      "Features": {"About": true, "BucketBased": false, "CleanUp": false,
                   "DuplicateFiles": false, "PublicLink": false,
                   "Purge": true}
    })");
    QVERIFY(local.has_value());
    QVERIFY(local->about);
    QVERIFY(!local->publicLink);
    QVERIFY(!local->cleanUp);
    QVERIFY(!local->duplicateFiles);
    QCOMPARE(local->hashes, (QStringList{"md5", "sha1", "whirlpool"}));

    const auto drive = parseBackendFeatures(
        R"({"Hashes": [], "Features": {"About": true, "CleanUp": true,
            "DuplicateFiles": true, "PublicLink": true}})");
    QVERIFY(drive.has_value());
    QVERIFY(drive->about && drive->cleanUp && drive->duplicateFiles &&
            drive->publicLink);
    QVERIFY(drive->hashes.isEmpty());
  }

  // T_FEAT_PERMISSIVE: a feature the answer leaves out keeps its action on;
  // what is not an answer is nullopt.
  void T_FEAT_PERMISSIVE() {
    const auto empty = parseBackendFeatures(R"({"Features": {}})");
    QVERIFY(empty.has_value());
    QVERIFY(empty->about && empty->publicLink && empty->cleanUp);
    QVERIFY(!empty->duplicateFiles);

    const auto notBool =
        parseBackendFeatures(R"({"Features": {"About": "no"}})");
    QVERIFY(notBool.has_value());
    QVERIFY(notBool->about);

    QVERIFY(!parseBackendFeatures("").has_value());
    QVERIFY(!parseBackendFeatures("[]").has_value());
    QVERIFY(!parseBackendFeatures(R"({"Name": "x"})").has_value());
    QVERIFY(!parseBackendFeatures("2026/12/08 ERROR : boom").has_value());
  }

  // T_FEAT_RCLONE: the real rclone answers for a memory remote (no
  // PublicLink, no About, no CleanUp) through `rclone backend features`.
  void T_FEAT_RCLONE() {
    const QString rclone = qEnvironmentVariable("RB_TEST_RCLONE");
    if (rclone.isEmpty()) {
      // QSKIP with one argument is a C++20 extension for clang -Werror
      // (macOS, FreeBSD, OpenBSD); this is what the macro expands to
      QTest::qSkip("RB_TEST_RCLONE not set", __FILE__, __LINE__);
      return;
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString conf = dir.filePath(QStringLiteral("rclone.conf"));
    QFile f(conf);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[mem]\ntype = memory\n");
    f.close();

    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(rclone, {QStringLiteral("backend"), QStringLiteral("features"),
                     QStringLiteral("mem:"), QStringLiteral("--config"), conf});
    QVERIFY(p.waitForFinished(30000));
    QCOMPARE(p.exitCode(), 0);
    const auto mem = parseBackendFeatures(p.readAllStandardOutput());
    QVERIFY(mem.has_value());
    QVERIFY(!mem->publicLink);
    QVERIFY(!mem->cleanUp);
    QVERIFY(!mem->duplicateFiles);
    QVERIFY(mem->hashes.contains(QStringLiteral("md5")));
  }
};

QTEST_GUILESS_MAIN(TestBackendFeatures)
#include "tst_backend_features.moc"
