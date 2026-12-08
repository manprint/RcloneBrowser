#include <QtTest>
#include <QtWidgets>

#include "progress_dialog.h"
#include "rb_test_support.h"

class TestProgressDialog : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() { rbInitTestEnvironment(); }

  // T-PROGRESS-DELETE: a modeless progress window (Link, Tree, Size, About,
  // Check, Dedupe, Export) and its process go away once it is closed; both
  // used to stay in memory for every use.
  void T_PROGRESS_DELETE() {
    auto *process = new QProcess();
    process->setProgram(QStringLiteral("/nonexistent/rb-no-such-program"));
    QPointer<QProcess> processAlive(process);
    auto *dialog = new ProgressDialog(QStringLiteral("Test"),
                                      QStringLiteral("Running... "),
                                      QStringLiteral("message"), process,
                                      nullptr, false);
    QPointer<ProgressDialog> dialogAlive(dialog);
    dialog->deleteWhenClosed(process);
    dialog->allowToClose();
    dialog->show();

    auto *label = dialog->findChild<QLabel *>(QStringLiteral("labelOperation"));
    QVERIFY(label);
    QTRY_COMPARE_WITH_TIMEOUT(label->text(), QStringLiteral("Error "), 5000);

    dialog->reject();
    QTRY_VERIFY_WITH_TIMEOUT(dialogAlive.isNull(), 5000);
    QVERIFY(processAlive.isNull());
  }

  // T-PROGRESS-DELETE-RUNNING: Esc or Cancel closes the window while the
  // process still runs: the dialog goes away without waiting for the process
  // and without its end reaching the deleted window.
  void T_PROGRESS_DELETE_RUNNING() {
    auto *process = new QProcess();
    process->setProgram(QStringLiteral("/bin/sh"));
    process->setArguments({QStringLiteral("-c"),
                           QStringLiteral("echo started; exec sleep 30")});
    QPointer<QProcess> processAlive(process);
    auto *dialog = new ProgressDialog(QStringLiteral("Test"),
                                      QStringLiteral("Running... "),
                                      QStringLiteral("message"), process,
                                      nullptr, false);
    QPointer<ProgressDialog> dialogAlive(dialog);
    dialog->deleteWhenClosed(process);
    dialog->allowToClose();
    dialog->show();
    auto *output = dialog->findChild<QPlainTextEdit *>(QStringLiteral("output"));
    QVERIFY(output);
    QTRY_VERIFY_WITH_TIMEOUT(
        output->toPlainText().contains(QStringLiteral("started")), 5000);
    QCOMPARE(process->state(), QProcess::Running);

    QElapsedTimer timer;
    timer.start();
    dialog->reject();
    QTRY_VERIFY_WITH_TIMEOUT(dialogAlive.isNull(), 5000);
    QVERIFY(processAlive.isNull());
    QVERIFY2(timer.elapsed() < 5000, "the dialog waited for the process");
  }

  // T-PROGRESS-REDACT: rclone's -vv echo of a credential read from the
  // environment is masked in the output of the window.
  void T_PROGRESS_REDACT() {
    auto *process = new QProcess();
    process->setProgram(QStringLiteral("/bin/sh"));
    process->setArguments(
        {QStringLiteral("-c"),
         QStringLiteral("echo 'DEBUG : Setting --rc-pass \"pw-SECRET-1\" from "
                        "environment variable RCLONE_RC_PASS=\"pw-SECRET-1\"'")});
    ProgressDialog dialog(QStringLiteral("Test"), QStringLiteral("Running... "),
                          QStringLiteral("message"), process, nullptr, false);
    process->setParent(&dialog);
    auto *label = dialog.findChild<QLabel *>(QStringLiteral("labelOperation"));
    QVERIFY(label);
    QTRY_COMPARE_WITH_TIMEOUT(label->text(), QStringLiteral("Finished "), 5000);
    auto *output = dialog.findChild<QPlainTextEdit *>(QStringLiteral("output"));
    QVERIFY(output);
    const QString text = output->toPlainText();
    QVERIFY2(text.contains(QStringLiteral("RCLONE_RC_PASS=***")),
             qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("pw-SECRET-1")), qPrintable(text));
  }
};

QTEST_MAIN(TestProgressDialog)
#include "tst_progress_dialog.moc"
