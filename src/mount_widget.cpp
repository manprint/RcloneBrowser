#include "mount_widget.h"
#include "command_line.h"
#include "global.h"
#include "job_log.h"
#include "mount_launch.h"
#include "output_redaction.h"
#include "rclone_process.h"
#include "rclone_format.h"
#include "utils.h"

namespace {

constexpr int kMaxOutputLines = 10000;
// how often the system is asked whether the folder is mounted by now
constexpr int kReadyIntervalMs = 250;
// how often the mount is asked for the uploads its cache still has to do
constexpr int kUploadsIntervalMs = 10000;
// how long a mount may stay silent about its rc address before the address of
// its --rc-addr is used
constexpr int kRcAddressWaitMs = 3000;
// how long rclone may run on after the folder was unmounted
constexpr int kEndAfterUnmountMs = 30000;
// where the mount cannot be seen, one which ends sooner never worked
constexpr int kWorkedMs = 30000;

// The path the system lists for a file system mounted at `folder`.
QString mountPathOf(const QString &folder) {
  const QString clean = QDir::cleanPath(QDir().absoluteFilePath(folder));
  // something is mounted there already: following links could block on it
  if (mountsAt(clean) > 0) {
    return clean;
  }
  const QString real = QFileInfo(clean).canonicalFilePath();
  return real.isEmpty() ? clean : real;
}

} // namespace

MountWidget::MountWidget(QProcess *process, const QString &remote,
                         const QString &folder, const QStringList &args,
                         const QString &script, const QString &uniqueID,
                         const QString &info, QWidget *parent)
    : QWidget(parent), mReadyTimer(new QTimer(this)),
      mUploadsTimer(new QTimer(this)), mScript(script), mFolder(folder),
      mFixedRcUrl(fixedRcUrl(args)), mProcess(process),
      mRc(new RcClient(this)) {
  ui.setupUi(this);

  // rclone at -vv and a script can print for weeks: the widget keeps the last
  // lines, the job log keeps them all
  ui.output->setMaximumBlockCount(kMaxOutputLines);
  ui.sOutput->setMaximumBlockCount(kMaxOutputLines);

  updateStartFinishInfo();

  mUniqueID = uniqueID;
  mScriptProcess = new QProcess(this);
  // the script's errors are shown too (only its stdout used to be read)
  mScriptProcess->setProcessChannelMode(QProcess::MergedChannels);

  // args carry no rc credentials (I-5): they travel in the environment
  mCommand = commandLineForClipboard(QDir::toNativeSeparators(GetRclone()), args,
                                     nativeShell());

  ui.showOutput->setToolTip(mCommand);

  QString screenInfo;
  if (info == "") {
    screenInfo = QString("%1 on %2").arg(remote).arg(folder);
  } else {
    screenInfo = info;
  }

  QString screenInfoTrimmed;
  if (screenInfo.length() > 140) {
    screenInfoTrimmed = screenInfo.left(57) + "..." + screenInfo.right(80);
  } else {
    screenInfoTrimmed = screenInfo;
  }

  ui.info->setText(screenInfoTrimmed);
  ui.info->setCursorPosition(0);

  ui.remote->setText(remote);
  ui.remote->setCursorPosition(0);
  ui.remote->setToolTip(remote);

  ui.folder->setText(folder);
  ui.folder->setCursorPosition(0);
  ui.folder->setToolTip(folder);

  ui.details->setVisible(false);

  auto settings = GetSettings();

  int fontsize = 0;
  fontsize = (settings->value("Settings/fontSize").toInt());

#if !defined(Q_OS_MACOS)
  fontsize--;
#endif

  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  QFontMetrics fm(font);

  font.setPointSize(font.pointSize() + fontsize);

  ui.output->setFont(font);
  ui.sOutput->setFont(font);

  ui.details->setVisible(false);
  ui.output->setVisible(false);
  ui.sOutput->setVisible(false);
  ui.l_script->setVisible(false);

  if (script.isEmpty()) {
    ui.showScriptOutput->setVisible(false);
    ui.l_script->setVisible(false);
  } else {
    ui.l_script->setStyleSheet("QLabel { color: green; font-weight: bold;}");
    ui.l_script->setText("Running");
    ui.showScriptOutput->setToolTip(script);
  }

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

  ui.showScriptOutput->setIcon(
      QIcon(":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
  ui.showScriptOutput->setIconSize(QSize(24, 24));

  ui.cancel->setIcon(
      QIcon(":media/images/qbutton_icons/cancel" + img_add + ".png"));
  ui.cancel->setIconSize(QSize(24, 24));

  ui.copy->setIcon(
      QIcon(":media/images/qbutton_icons/copy" + img_add + ".png"));
  ui.copy->setIconSize(QSize(24, 24));

  ui.showDetails->setStyleSheet(
      "QToolButton { border: 0; color: green; font-weight: bold;}");
  ui.showDetails->setToolTip("Show details");
  ui.showDetails->setStatusTip("Show details");

  ui.remount->setIcon(
      QIcon(":media/images/qbutton_icons/refresh" + img_add + ".png"));
  ui.remount->setIconSize(QSize(24, 24));
  ui.remount->setVisible(false);
  QObject::connect(ui.remount, &QToolButton::clicked, this,
                   [this]() { emit remountRequested(); });

  // rclone starts long before the folder is there: it connects to the remote
  // first, and this can fail
  mMountPath = mountPathOf(folder);
  mMountsBefore = mountsAt(mMountPath);
  QObject::connect(mReadyTimer, &QTimer::timeout, this,
                   &MountWidget::checkMounted);
  if (mMountsBefore < 0) {
    showMounted();
  } else {
    ui.showDetails->setText("  Mounting");
    mReadyTimer->start(kReadyIntervalMs);
  }

  QObject::connect(mUploadsTimer, &QTimer::timeout, this,
                   [this]() { askUploads(kUploadsIntervalMs / 2, nullptr); });

  QObject::connect(mProcess, &QProcess::started, this, [this]() {
    QTimer::singleShot(kRcAddressWaitMs, this, [this]() {
      if (isRunning && mRcEnabled && mRcUrl.isEmpty() &&
          mFixedRcUrl.isValid()) {
        setRcUrl(mFixedRcUrl);
      }
    });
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

  QObject::connect(mScriptProcess, &QProcess::readyRead, this, [=]() {
    QString line;

    while (mScriptProcess->canReadLine()) {
      line = mScriptProcess->readLine().trimmed();
      appendOutput(line, true);
    }
  });

  QObject::connect(mScriptProcess, &QProcess::started, this,
                   [=]() { mScriptRunning = true; });

  QObject::connect(
      mScriptProcess, &QProcess::errorOccurred, this,
      [=](QProcess::ProcessError error) {
        mScriptRunning = false;
        QString errorString =
            QMetaEnum::fromType<QProcess::ProcessError>().valueToKey(error);

        ui.l_script->setStyleSheet("QLabel { color: red; font-weight: bold;}");
        ui.l_script->setText("Process error: " + errorString);
      });

  QObject::connect(
      mScriptProcess,
      static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
          &QProcess::finished),
      this, [=](int status, QProcess::ExitStatus) {
        mScriptRunning = false;
        // a last line without a newline is never a whole line for readLine
        const QString rest =
            QString::fromUtf8(mScriptProcess->readAll()).trimmed();
        if (!rest.isEmpty()) {
          appendOutput(rest, true);
        }
        if (status == 0) {

          if (iconsColour == "white") {

            ui.l_script->setStyleSheet("QLabel {font-weight: bold;}");
            ui.l_script->setText("Finished");

          } else {

            // the theme picks the colour only: exit code 0 is no error
            ui.l_script->setStyleSheet(
                "QLabel { color: black; font-weight: bold;}");
            ui.l_script->setText("Finished");
          }

        } else {

          ui.l_script->setStyleSheet(
              "QLabel { color: red; font-weight: bold;}");
          ui.l_script->setText(
              "Error (returned error code: " + QString::number(status) + ")");
        }
      });

  QObject::connect(ui.refreshCache, &QToolButton::clicked, this, [this]() {
    // rclone's vfs/refresh rejects a JSON boolean for "recursive" (it wants
    // the string, as `rclone rc vfs/refresh recursive=true` sends it)
    mRc->call("vfs/refresh", QJsonObject{{"recursive", "true"}}, this,
              [this](const RcReply &reply) {
                if (reply.ok) {
                  ui.output->appendPlainText("Refresh cache: OK");
                } else {
                  ui.output->appendPlainText("Refresh cache failed: " +
                                             reply.error);
                }
              });
  });

  QObject::connect(ui.copy, &QToolButton::clicked, this, [=]() {
    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->setText(mCommand);
  });

  QObject::connect(
      ui.showScriptOutput, &QToolButton::toggled, this, [=](bool checked) {
        ui.sOutput->setVisible(checked);
        ui.l_script->setVisible(checked);

        if (checked) {
          ui.showScriptOutput->setIcon(QIcon(
              ":media/images/qbutton_icons/vdownarrow" + img_add + ".png"));
          ui.showScriptOutput->setIconSize(QSize(24, 24));
        } else {
          ui.showScriptOutput->setIcon(QIcon(
              ":media/images/qbutton_icons/vrightarrow" + img_add + ".png"));
          ui.showScriptOutput->setIconSize(QSize(24, 24));
        }
      });

  QObject::connect(
      ui.showOutput, &QToolButton::toggled, this, [=](bool checked) {
        ui.output->setVisible(checked);
        // ui.l_rclone->setVisible(checked);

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

  QObject::connect(ui.cancel, &QToolButton::clicked, this, [this]() {
    if (!isRunning) {
      emit closed();
      return;
    }
    if (mAsking) {
      return;
    }
    mAsking = true;
    // the question names the uploads of this moment
    askUploads(2000, [this]() {
      askUnmount();
      mAsking = false;
    });
  });

  QObject::connect(mProcess, &QProcess::readyRead, this, [this]() {
    static const QRegularExpression rxUrl(
        "^.+Serving\\sremote\\scontrol\\son\\s(\\S+)$");

    while (mProcess->canReadLine()) {
      const QString line = QString::fromUtf8(mProcess->readLine()).trimmed();
      appendOutput(line, false);
      // we capture RC port here from rclone output; it is printed once, and a
      // verbose mount prints a lot
      if (mRcPort != "0") {
        continue;
      }
      const QRegularExpressionMatch m = rxUrl.match(line);
      if (!m.hasMatch()) {
        continue;
      }
      // the URL as printed by rclone (it binds the --rc-addr host as given)
      QUrl url(m.captured(1));
      if (!url.isValid() || url.scheme() != "http" || url.host().isEmpty()) {
        QString port = m.captured(1);
        port.remove('/');
        port = port.mid(port.lastIndexOf(':') + 1);
        url = QUrl("http://127.0.0.1:" + port + "/");
      }
      setRcUrl(url);
    }
  });

  // the end of the mount, from finished() or from an rclone that could not
  // start, which emits no finished() (the mount stayed "Mounted")
  auto onMountEnd = [=](int status, QProcess::ExitStatus exitStatus) {
        const bool lostMount = isLost(status, exitStatus);
        // a last line without a newline is never a whole line for readLine
        const QString rest = QString::fromUtf8(mProcess->readAll()).trimmed();
        if (!rest.isEmpty()) {
          appendOutput(rest, false);
        }
        mProcess->deleteLater();
        isRunning = false;
        // an rclone stopped by the user (it was not mounted yet, or it stayed
        // after the unmount) ends with an error code of its own
        const bool ok =
            (status == 0 && exitStatus == QProcess::NormalExit) || mStopped;
        mUnmounting = false;
        mReadyTimer->stop();
        mUploadsTimer->stop();
        mPendingUploads = 0;
        ui.refreshCache->setEnabled(false);
        ui.remount->setVisible(true);
        mRc->clearEndpoint();

        // we terminate script as well
        if (mScriptRunning) {
          mScriptProcess->kill();
        }

        // an rclone that failed before the folder was there mounted nothing
        QString info =
            (mMounted ? "Mounted " : "Mount ") + ui.info->text();
        mStatus = "0_zmount_mounted";
        ui.showDetails->setToolTip("Show details");
        ui.showDetails->setStatusTip("Show details");
        QString infoTrimmed;
        if (info.length() > 140) {
          infoTrimmed = info.left(57) + "..." + info.right(80);
        } else {
          infoTrimmed = info;
        }
        ui.info->setText(infoTrimmed);
        ui.info->setCursorPosition(0);

        if (ok) {
          if (iconsColour == "white") {
            ui.showDetails->setStyleSheet(
                "QToolButton { border: 0; font-weight: bold;}");
          } else {
            ui.showDetails->setStyleSheet(
                "QToolButton { border: 0; color: black; font-weight: bold;}");
          }
          ui.showDetails->setText("  Finished");
          mStatus = "1_zmount_finished";
          ui.showDetails->setToolTip("Show details");
          ui.showDetails->setStatusTip("Show details");
        } else {
          ui.showDetails->setStyleSheet(
              "QToolButton { border: 0; color: red; font-weight: bold;}");
          ui.showDetails->setText("  Error");
          mStatus = "1_zmount_error";
          ui.showDetails->setToolTip("Show details");
          ui.showDetails->setStatusTip("Show details");
        }
        ui.cancel->setToolTip("Close");
        ui.cancel->setStatusTip("Close");
        ui.cancel->setEnabled(true);

        mFinishDateTime = QDateTime::currentDateTime();
        updateStartFinishInfo();
        if (mLogFile && mLogFile->isOpen()) {
          mLogFile->write(
              (jobLogTrailer(QStringLiteral("%1 (exit code %2)")
                                 .arg(ok ? QStringLiteral("Finished")
                                                  : QStringLiteral("Error"))
                                 .arg(status),
                             mFinishDateTime) +
               QLatin1Char('\n'))
                  .toUtf8());
          mLogFile->close();
        }
        emit finished();
        if (lostMount) {
          reportLost();
        }
      };
  QObject::connect(
      mProcess,
      static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
          &QProcess::finished),
      this, onMountEnd);
  // queued, as in JobWidget: the error can come from inside start()
  QObject::connect(
      mProcess, &QProcess::errorOccurred, this,
      [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && isRunning) {
          appendOutput(mProcess->errorString(), false);
          onMountEnd(-1, QProcess::CrashExit);
        }
      },
      Qt::QueuedConnection);
}

MountWidget::~MountWidget() {
  // the post-mount script and an unmount
  StopChildProcesses(this);
}

void MountWidget::setRcUrl(const QUrl &url) {
  mRcUrl = url;
  mRcPort = QString::number(url.port(80));
  mRc->setEndpoint(mRcUrl, mRcCredentials);
  ui.refreshCache->setEnabled(mRcEnabled);
  if (mRcEnabled) {
    mUploadsTimer->start(kUploadsIntervalMs);
  }
  if (mScript.isEmpty()) {
    return;
  }
  if (mMounted) {
    startScript();
    return;
  }
  // rclone serves the remote control before it connects to the remote: a script
  // started now would find the empty folder. The wait has a limit, the mount
  // may be one the system lists under another path.
  QTimer::singleShot(mScriptWaitMs, this, [this]() { startScript(); });
}

void MountWidget::checkMounted() {
  if (!isRunning) {
    mReadyTimer->stop();
    return;
  }
  if (mountsAt(mMountPath) > mMountsBefore) {
    mReadyTimer->stop();
    showMounted();
  }
}

void MountWidget::showMounted() {
  mMounted = true;
  if (!mUnmounting) {
    ui.showDetails->setText("  Mounted");
  }
  if (!mRcUrl.isEmpty()) {
    startScript();
  }
}

void MountWidget::startScript() {
  // a mount without a script starts nothing (an empty program only fails to
  // start)
  if (mScript.isEmpty() || mScriptStarted || !isRunning || mUnmounting) {
    return;
  }
  mScriptStarted = true;
  QStringList sargs;

  sargs << GetRclone();
  sargs << mRcPort;

  // positional credentials are the one I-5 exception (D7), kept for
  // existing scripts; the environment carries them as well
  sargs << mRcCredentials.user;
  sargs << mRcCredentials.pass;
  sargs << mFolder;

  QProcessEnvironment env = RcloneEnvironment(RcloneEnvMode::Parsed);
  applyRcCredentials(env, mRcCredentials);
  env.insert("RB_RC_PORT", mRcPort);
  mScriptProcess->setProcessEnvironment(env);

  mScriptProcess->start(QDir::toNativeSeparators(mScript), sargs,
                        QIODevice::ReadOnly);
}

// Asks the mount for the uploads its cache still has to do, then runs `done`,
// also when the mount cannot be asked.
void MountWidget::askUploads(int timeoutMs, const std::function<void()> &done) {
  if (!mRcEnabled || !mRc->hasEndpoint()) {
    if (done) {
      done();
    }
    return;
  }
  mRc->call(
      "vfs/stats", QJsonObject(), this,
      [this, done](const RcReply &reply) {
        // no answer: the last known number stays
        if (reply.ok && isRunning) {
          const VfsUploads uploads = parseVfsUploads(reply.result);
          mPendingUploads = uploads.pending();
          if (!uploads.hasCache) {
            mUploadsTimer->stop();
          }
          if (mMounted && !mUnmounting && mUnmountingError == "0") {
            ui.showDetails->setText(
                mPendingUploads == 0
                    ? QStringLiteral("  Mounted")
                    : "  " + tr("Mounted, %n file(s) to upload", nullptr,
                                mPendingUploads));
          }
        }
        if (done) {
          done();
        }
      },
      timeoutMs);
}

void MountWidget::askUnmount() {
  // it may have ended while it was asked for its uploads
  if (!isRunning) {
    return;
  }
  QString text = QString("Do you want to unmount?\n\n %2 \n\n mounted to \n\n %1")
                     .arg(mFolder)
                     .arg(ui.remote->text());
  if (mPendingUploads > 0) {
    text += "\n\n" +
            tr("%n file(s) of its cache are not uploaded yet. They stay in the "
               "cache of this computer, and rclone uploads them when the same "
               "remote is mounted again with the same cache options.",
               nullptr, mPendingUploads);
  }
  QMessageBox box(mPendingUploads > 0 ? QMessageBox::Warning
                                      : QMessageBox::Question,
                  "Unmount", text, QMessageBox::Yes | QMessageBox::No, this);
  box.setDefaultButton(QMessageBox::No);
  QPushButton *force = nullptr;
#if !defined(Q_OS_WIN32)
  if (mUnmountingError != "0") {
    // the plain unmount failed before
    box.setInformativeText(
        tr("The last unmount failed because the mount is in use. A forced "
           "unmount detaches it anyway: programs which still have files open "
           "there can lose what they did not write yet."));
    force = box.addButton(tr("Force unmount"), QMessageBox::DestructiveRole);
  }
#endif
  const int button = box.exec();
  if (force && box.clickedButton() == force) {
    forceUnmount();
  } else if (button == QMessageBox::Yes) {
    cancel();
  }
}

void MountWidget::cancel() {
  if (!isRunning) {
    return;
  }

#if defined(Q_OS_WIN32)
  beginUnmount();
  if (!mRc->hasEndpoint()) {
    // no rc address known (its output goes to a log file): the mount ends with
    // the process, and the uploads left in the cache wait for the next one
    mProcess->kill();
    return;
  }
  // requires rclone version at least 1.50
  mRc->call("core/quit", QJsonObject(), this, [this](const RcReply &reply) {
    if (reply.ok) {
      endAfterUnmount();
      return;
    }
    // the process may already have exited: do not revert the final state
    if (isRunning) {
      showUnmountFailed(reply.httpStatus != 0
                            ? QString::number(reply.httpStatus)
                            : QString("1"),
                        "core/quit: " + reply.error);
    }
  });
#else
  if (!mMounted) {
    // nothing is mounted yet: there is only rclone to stop
    beginUnmount();
    mStopped = true;
    mProcess->terminate();
    endAfterUnmount();
    return;
  }
#if defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD)
  runUnmount({"umount", mFolder});
#else
  runUnmount(fuseUnmountCommand(mFolder));
#endif
#endif
}

void MountWidget::forceUnmount() {
  if (!isRunning) {
    return;
  }
#if defined(Q_OS_WIN32)
  cancel();
#else
  runUnmount(fuseForceUnmountCommand(mFolder));
#endif
}

void MountWidget::beginUnmount() {
  mUnmountingError = "0";
  mUnmounting = true;
  ui.showDetails->setStyleSheet(
      "QToolButton { border: 0; color: green; font-weight: bold;}");
  ui.showDetails->setText("  Unmounting");
  ui.cancel->setEnabled(false);
}

#if !defined(Q_OS_WIN32)
void MountWidget::runUnmount(const QStringList &command) {
  beginUnmount();

  // owned by the widget: a widget closed while unmounting does not leak it
  QProcess *pUnmount = new QProcess(this);
  pUnmount->setProcessChannelMode(QProcess::MergedChannels);

  QObject::connect(
      pUnmount,
      static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
          &QProcess::finished),
      this, [=](int status, QProcess::ExitStatus exitStatus) {
        pUnmount->deleteLater();
        if (exitStatus != QProcess::NormalExit) {
          status = -1;
        }
        if (status != 0) {
          // the mount may have ended by itself in the meantime
          if (isRunning) {
            showUnmountFailed(
                QString::number(status),
                QString::fromLocal8Bit(pUnmount->readAll()).trimmed());
          }
        } else {
          mUnmountingError = "0";
          endAfterUnmount();
        }
      });
  // a missing program emits no finished(): without this the mount stays
  // "Unmounting" with the cancel button disabled
  QObject::connect(pUnmount, &QProcess::errorOccurred, this,
                   [=](QProcess::ProcessError error) {
                     if (error != QProcess::FailedToStart) {
                       return;
                     }
                     pUnmount->deleteLater();
                     showUnmountFailed("-1", pUnmount->errorString());
                   });

  pUnmount->start(command.first(), command.mid(1));
}
#endif

void MountWidget::endAfterUnmount() {
  QTimer::singleShot(kEndAfterUnmountMs, this, [this]() {
    if (!isRunning || !mUnmounting) {
      return;
    }
    appendOutput(tr("rclone still runs after the unmount: it is stopped."),
                 false);
    mStopped = true;
    mProcess->terminate();
    QTimer::singleShot(5000, this, [this]() {
      if (isRunning && mUnmounting) {
        mProcess->kill();
      }
    });
  });
}

bool MountWidget::isLost(int status, QProcess::ExitStatus exitStatus) const {
  if (mUnmounting || mStopped) {
    return false;
  }
  if (exitStatus == QProcess::NormalExit &&
      (status == 0 || status == 128 + 2 || status == 128 + 15)) {
    // unmounted by another program, or stopped with a signal (SIGINT, SIGTERM)
    return false;
  }
  if (mReplacesLost) {
    return true;
  }
  return mMounted &&
         (mMountsBefore >= 0 ||
          mStartDateTime.msecsTo(QDateTime::currentDateTime()) >= kWorkedMs);
}

void MountWidget::reportLost() {
#if !defined(Q_OS_WIN32)
  // a killed rclone leaves its mount in the list of the system: every access
  // fails ("Transport endpoint is not connected"), a new mount there too
  if (mMountsBefore >= 0 && mountsAt(mMountPath) > mMountsBefore) {
    const QStringList command = fuseForceUnmountCommand(mFolder);
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(process, &QProcess::finished, this,
                     [this, process](int status, QProcess::ExitStatus) {
                       process->deleteLater();
                       if (status != 0) {
                         appendOutput("Unmount error: " +
                                          QString::fromLocal8Bit(
                                              process->readAll())
                                              .trimmed(),
                                      false);
                       }
                       emit lost();
                     });
    QObject::connect(process, &QProcess::errorOccurred, this,
                     [this, process](QProcess::ProcessError error) {
                       if (error == QProcess::FailedToStart) {
                         process->deleteLater();
                         emit lost();
                       }
                     });
    process->start(command.first(), command.mid(1));
    return;
  }
#endif
  emit lost();
}

void MountWidget::showUnmountFailed(const QString &code,
                                    const QString &reason) {
  mUnmountingError = code;
  mUnmounting = false;
  if (!reason.isEmpty()) {
    appendOutput("Unmount error: " + reason, false);
  }
  ui.cancel->setEnabled(true);
  ui.showDetails->setStyleSheet(
      "QToolButton { border: 0; color: red; font-weight: bold;}");
  ui.showDetails->setText("  Mounted");
  mStatus = "0_zmount_mounted";
  QString tip = "Unmounting failed - check if mount"
                " is not used by other programs";
  ui.showDetails->setStatusTip(tip);
  if (!reason.isEmpty()) {
    tip += "\n\n" + reason;
  }
  ui.showDetails->setToolTip(tip);
}

void MountWidget::setRcCredentials(const RcCredentials &creds,
                                   bool rcEnabled) {
  mRcCredentials = creds;
  mRcEnabled = rcEnabled;
}

void MountWidget::setJobLog(QFile *file) {
  delete mLogFile;
  mLogFile = file;
  if (mLogFile) {
    mLogFile->setParent(this);
  }
}

void MountWidget::noteLogProblem(const QString &error) {
  ui.output->appendPlainText(QStringLiteral("Cannot write the job log: ") +
                             error);
}

void MountWidget::appendOutput(const QString &rawLine, bool script) {
  // rclone echoes the rc login it reads from the environment at -vv, and the
  // script gets it as $3 and $4
  const QString line =
      redactOutput(rawLine, {mRcCredentials.user, mRcCredentials.pass});
  (script ? ui.sOutput : ui.output)->appendPlainText(line);
  if (mLogFile && mLogFile->isOpen()) {
    mLogFile->write(
        ((script ? QStringLiteral("[script] ") : QString()) + line +
         QLatin1Char('\n'))
            .toUtf8());
    mLogFile->flush();
  }
}

QString MountWidget::getUniqueID() { return mUniqueID; }
QString MountWidget::getUnmountingError() { return mUnmountingError; }
QDateTime MountWidget::getStartDateTime() { return mStartDateTime; }

void MountWidget::updateStartFinishInfo() {
  JobOutcome outcome = JobOutcome::Running;
  if (mStatus == "1_zmount_finished") {
    outcome = JobOutcome::Ok;
  } else if (mStatus == "1_zmount_error") {
    outcome = JobOutcome::Failed;
  }
  ui.le_StartFinishInfo->setText(
      startFinishHtml(mStartDateTime, mFinishDateTime, outcome));
}

QString MountWidget::getStatus() { return mStatus; }

QStringList MountWidget::filterFields() const {
  return {ui.info->text(), ui.remote->text(), ui.folder->text()};
}
