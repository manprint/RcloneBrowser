#include <QtTest>

#include "output_redaction.h"

class TestOutputRedaction : public QObject {
  Q_OBJECT

private slots:
  // T_RED_ENV_FLAG: the -vv echo of rclone 1.75/1.76 for a flag read from the
  // environment loses both copies of a credential value.
  void T_RED_ENV_FLAG() {
    const QString line = QStringLiteral(
        "2026/12/08 18:20:52 DEBUG : Setting --rc-pass \"s3cr3tXYZ\" from "
        "environment variable RCLONE_RC_PASS=\"s3cr3tXYZ\"");
    const QString out = redactOutput(line);
    QVERIFY(!out.contains(QStringLiteral("s3cr3tXYZ")));
    QCOMPARE(out, QStringLiteral("2026/12/08 18:20:52 DEBUG : Setting "
                                 "--rc-pass *** from environment variable "
                                 "RCLONE_RC_PASS=***"));

    const QString key = redactOutput(QStringLiteral(
        "DEBUG : Setting --s3-secret-access-key \"a b\\\"c\" from environment "
        "variable RCLONE_S3_SECRET_ACCESS_KEY=\"a b\\\"c\""));
    QCOMPARE(key, QStringLiteral("DEBUG : Setting --s3-secret-access-key *** "
                                 "from environment variable "
                                 "RCLONE_S3_SECRET_ACCESS_KEY=***"));

    // the rc user name is half of the login
    QVERIFY(!redactOutput(QStringLiteral(
                              "Setting --rc-user \"rb-abcdef\" from environment "
                              "variable RCLONE_RC_USER=\"rb-abcdef\""))
                 .contains(QStringLiteral("rb-abcdef")));
  }

  // T_RED_ENV_PLAIN: a value that is no credential stays readable.
  void T_RED_ENV_PLAIN() {
    const QString line = QStringLiteral(
        "DEBUG : Setting --webdav-user \"fabio\" from environment variable "
        "RCLONE_WEBDAV_USER=\"fabio\"");
    QCOMPARE(redactOutput(line), line);
    const QString transfers = QStringLiteral(
        "DEBUG : Setting --transfers \"8\" from environment variable "
        "RCLONE_TRANSFERS=\"8\"");
    QCOMPARE(redactOutput(transfers), transfers);
  }

  // T_RED_ENV_OPTION: the backend option forms of the same echo.
  void T_RED_ENV_OPTION() {
    QCOMPARE(redactOutput(QStringLiteral(
                 "DEBUG : Setting pass=\"obscured\" for \"tst\" from "
                 "environment variable RCLONE_CONFIG_TST_PASS")),
             QStringLiteral("DEBUG : Setting pass=*** for \"tst\" from "
                            "environment variable RCLONE_CONFIG_TST_PASS"));
    QCOMPARE(redactOutput(QStringLiteral(
                 "DEBUG : Setting webdav bearer_token=\"tok\" from "
                 "environment variable RCLONE_WEBDAV_BEARER_TOKEN")),
             QStringLiteral("DEBUG : Setting webdav bearer_token=*** from "
                            "environment variable RCLONE_WEBDAV_BEARER_TOKEN"));
    QCOMPARE(redactOutput(QStringLiteral(
                 "DEBUG : Setting token=\"{x}\" for s3 from environment "
                 "variable RCLONE_S3_TOKEN")),
             QStringLiteral("DEBUG : Setting token=*** for s3 from "
                            "environment variable RCLONE_S3_TOKEN"));
    // rclone's fatal error for a value it cannot use
    QCOMPARE(redactOutput(QStringLiteral(
                 "Invalid value when setting --rc-pass from environment "
                 "variable RCLONE_RC_PASS=\"x y\": bad")),
             QStringLiteral("Invalid value when setting --rc-pass from "
                            "environment variable RCLONE_RC_PASS=***: bad"));
  }

  // T_RED_SECRETS: known secrets are masked anywhere, the longest first;
  // values shorter than kMinSecretLength are left alone.
  void T_RED_SECRETS() {
    const QStringList secrets{QStringLiteral("rb-user01"),
                              QStringLiteral("rb-user01-and-more")};
    QCOMPARE(redactOutput(QStringLiteral("$3=rb-user01 $4=rb-user01-and-more"),
                          secrets),
             QStringLiteral("$3=*** $4=***"));
    QCOMPARE(redactOutput(QStringLiteral("a file named abc"),
                          QStringList{QStringLiteral("abc"), QString()}),
             QStringLiteral("a file named abc"));
  }

  // T_RED_MULTILINE: every line of a chunk is handled.
  void T_RED_MULTILINE() {
    const QString chunk = QStringLiteral(
        "first\nSetting --rc-pass \"p\" from environment variable "
        "RCLONE_RC_PASS=\"p\"\nlast\n");
    QCOMPARE(redactOutput(chunk),
             QStringLiteral("first\nSetting --rc-pass *** from environment "
                            "variable RCLONE_RC_PASS=***\nlast\n"));
  }

  // T_RED_NAMES: the credential variable names.
  void T_RED_NAMES() {
    for (const char *name :
         {"RCLONE_RC_PASS", "RCLONE_RC_USER", "RCLONE_CONFIG_PASS",
          "RCLONE_S3_SECRET_ACCESS_KEY", "RCLONE_S3_SESSION_TOKEN",
          "RCLONE_AZUREBLOB_SAS_URL", "RCLONE_CONFIG_X_TOKEN",
          "rclone_webdav_pass"}) {
      QVERIFY2(isCredentialEnvName(QString::fromLatin1(name)), name);
    }
    for (const char *name : {"RCLONE_TRANSFERS", "RCLONE_WEBDAV_USER",
                             "RCLONE_CONFIG_X_TYPE", "RCLONE_LOG_LEVEL"}) {
      QVERIFY2(!isCredentialEnvName(QString::fromLatin1(name)), name);
    }
  }
};

QTEST_GUILESS_MAIN(TestOutputRedaction)
#include "tst_output_redaction.moc"
