#include "stream_widget.h"
#include "command_line.h"
#include "output_redaction.h"
#include "rclone_process.h"
#include "rclone_format.h"
#include "utils.h"

StreamWidget::StreamWidget(QProcess *rclone, QProcess *player,
                           const QString &remote, const QString &stream,
                           const QStringList &args, QWidget *parent)
    : QWidget(parent), mRclone(rclone), mPlayer(player) {
  ui.setupUi(this);

  updateStartFinishInfo();

  QString remoteTrimmed;

  auto settings = GetSettings();
  // the rclone part is quoted for the native shell; the player command line is
  // typed by the user in shell syntax and is appended as it is
  mCommand = commandLineForClipboard(QDir::toNativeSeparators(GetRclone()), args,
                                     nativeShell()) +
             QStringLiteral(" | ") + stream;

  ui.showOutput->setToolTip(mCommand);

  if (remote.length() > 140) {
    remoteTrimmed = remote.left(57) + "..." + remote.right(80);
  } else {
    remoteTrimmed = remote;
  }

  ui.info->setText(remoteTrimmed);
  ui.info->setCursorPosition(0);

  ui.stream->setText(stream);
  ui.stream->setCursorPosition(0);
  ui.stream->setToolTip(stream);

  ui.remote->setText(remote);
  ui.remote->setCursorPosition(0);
  ui.remote->setToolTip(remote);

  ui.details->setVisible(false);

  int fontsize = 0;
  fontsize = (settings->value("Settings/fontSize").toInt());

#if !defined(Q_OS_MACOS)
  fontsize--;
#endif

  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  QFontMetrics fm(font);

  font.setPointSize(font.pointSize() + fontsize);

  ui.output->setFont(font);
  // rclone at -vv prints for as long as the stream plays
  ui.output->setMaximumBlockCount(10000);
  ui.output->setVisible(false);

  QString iconsColour = settings->value("Settings/iconsColour").toString();

  QString img_add = "";

  if (iconsColour == "white") {
    img_add = "_inv";
  }

  ui.showDetails->setIcon(
      QIcon(":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
  ui.showDetails->setIconSize(QSize(24, 24));

  ui.showOutput->setIcon(
      QIcon(":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
  ui.showOutput->setIconSize(QSize(24, 24));

  ui.cancel->setToolTip("Stop streaming");
  ui.cancel->setStatusTip("Stop streaming");

  ui.copy->setIcon(
      QIcon(":media/images/qbutton_icons/copy" + img_add + ".png"));
  ui.copy->setIconSize(QSize(24, 24));

  QObject::connect(ui.copy, &QToolButton::clicked, this, [=]() {
    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->setText(mCommand);
  });

  QObject::connect(
      ui.showDetails, &QToolButton::toggled, this, [=](bool checked) {
        ui.details->setVisible(checked);
        if (checked) {
          ui.showDetails->setIcon(QIcon(
              ":media/images/qbutton_icons/vdownarrow" + img_add + ".png"));
          ui.showDetails->setIconSize(QSize(24, 24));
        } else {
          ui.showDetails->setIcon(QIcon(
              ":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
          ui.showDetails->setIconSize(QSize(24, 24));
        }
      });

  QObject::connect(
      ui.showOutput, &QToolButton::toggled, this, [=](bool checked) {
        ui.output->setVisible(checked);
        if (checked) {
          ui.showOutput->setIcon(QIcon(
              ":media/images/qbutton_icons/vdownarrow" + img_add + ".png"));
          ui.showOutput->setIconSize(QSize(24, 24));
        } else {
          ui.showOutput->setIcon(QIcon(
              ":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
          ui.showOutput->setIconSize(QSize(24, 24));
        }
      });

  ui.cancel->setIcon(
      QIcon(":media/images/qbutton_icons/cancel" + img_add + ".png"));
  ui.cancel->setIconSize(QSize(24, 24));

  QObject::connect(ui.cancel, &QToolButton::clicked, this, [=]() {
    if (isRunning) {
      int button = QMessageBox::question(
          this, "Stop", QString("Do you want to stop %1 stream?").arg(remote),
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
      if (button == QMessageBox::Yes) {
        cancel();
      }
    } else {
      emit closed();
    }
  });

  // rclone's stdout goes to the player: what it says is on stderr, which
  // readyRead only reports for the read channel
  mRclone->setReadChannel(QProcess::StandardError);
  QObject::connect(mRclone, &QProcess::readyRead, this, [=]() {
    while (mRclone->canReadLine()) {
      ui.output->appendPlainText(
          redactOutput(QString::fromUtf8(mRclone->readLine()).trimmed()));
    }
  });

  // the end of the stream, from finished() or from an rclone that could not
  // start, which emits no finished() (the job stayed "Streaming")
  auto onRcloneEnd = [=](int status, QProcess::ExitStatus) {
        // a last line without a newline is never a whole line for readLine
        const QString rest =
            QString::fromUtf8(mRclone->readAllStandardError()).trimmed();
        if (!rest.isEmpty()) {
          ui.output->appendPlainText(redactOutput(rest));
        }
        mRclone->deleteLater();
        isRunning = false;

        QString info = "Streaming " + ui.info->text();
        QString infoTrimmed;
        if (info.length() > 140) {
          infoTrimmed = info.left(57) + "..." + info.right(80);
        } else {
          infoTrimmed = info;
        }
        ui.info->setText(infoTrimmed);
        ui.info->setCursorPosition(0);

        if (status == 0 || status == 9) {
          if (iconsColour == "white") {
            ui.showDetails->setStyleSheet(
                "QToolButton { border: 0; font-weight: bold;}");
          } else {
            ui.showDetails->setStyleSheet(
                "QToolButton { border: 0; color: black; font-weight: bold;}");
          }
          ui.showDetails->setText("  Finished");
          mStatus = "1_stream_finished";
        } else {
          ui.showDetails->setStyleSheet(
              "QToolButton { border: 0; color: red; font-weight: bold;}");
          ui.showDetails->setText("  Error");
          mStatus = "2_stream_error";
        }

        ui.cancel->setToolTip("Close");
        ui.cancel->setStatusTip("Close");

        mFinishDateTime = QDateTime::currentDateTime();
        updateStartFinishInfo();

        emit finished();
        //          emit closed();
      };
  QObject::connect(
      mRclone,
      static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
          &QProcess::finished),
      this, onRcloneEnd);
  // queued, as in JobWidget: the error can come from inside start()
  QObject::connect(
      mRclone, &QProcess::errorOccurred, this,
      [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && isRunning) {
          ui.output->appendPlainText(mRclone->errorString());
          if (mPlayer) {
            mPlayer->terminate();
          }
          onRcloneEnd(-1, QProcess::CrashExit);
        }
      },
      Qt::QueuedConnection);

  ui.showDetails->setStyleSheet(
      "QToolButton { border: 0; color: green; font-weight: bold;}");
  ui.showDetails->setText("  Streaming");
  mStatus = "0_stream_streaming";
}

StreamWidget::~StreamWidget() {}

void StreamWidget::startRclone(const QString &program,
                               const QStringList &args) {
  ApplyRcloneEnvironment(mRclone);
  // ReadOnly: the stream reads rclone's stderr (a WriteOnly process could not
  // be read, so rclone's errors never showed up), and rclone reads no stdin
  mRclone->start(program, args, QIODevice::ReadOnly);
}

void StreamWidget::cancel() {
  if (!isRunning) {
    return;
  }

  if (mPlayer) {
    mPlayer->terminate();
  }
  mRclone->kill();
  mRclone->waitForFinished();
}

QDateTime StreamWidget::getStartDateTime() { return mStartDateTime; }

void StreamWidget::updateStartFinishInfo() {
  JobOutcome outcome = JobOutcome::Running;
  if (mStatus == "1_stream_finished") {
    outcome = JobOutcome::Ok;
  } else if (mStatus == "2_stream_error") {
    outcome = JobOutcome::Failed;
  }
  ui.le_StartFinishInfo->setText(
      startFinishHtml(mStartDateTime, mFinishDateTime, outcome));
}

QString StreamWidget::getStatus() { return mStatus; }

QStringList StreamWidget::filterFields() const {
  return {ui.info->text(), ui.remote->text(), ui.stream->text()};
}
