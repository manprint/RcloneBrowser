#include "preferences_dialog.h"
#include "job_log.h"
#include "rclone_process.h"
#include "rclone_version.h"
#include "serve_options.h"
#include "update_check.h"
#include "utils.h"

#include <QRegularExpression>
#include <QRegularExpressionValidator>

PreferencesDialog::PreferencesDialog(QWidget *parent) : QDialog(parent) {

  ui.setupUi(this);

  // hide elements used for testing only

  ui.cb_font_6->hide();
  ui.cb_font_7->hide();
  ui.cb_font_8->hide();
  ui.cb_font_9->hide();

  ui.cb_button_4->hide();

  ui.le_remote_icon_scale->setValidator(new QRegularExpressionValidator(
      QRegularExpression("[0-9]{0,2}([.,][0-9]?)?"), this));

  // the dialog height is locked below: reserve the room of the slug error
  // (hidden by default) and of a two-line rclone test result
  ui.rcloneUpdateRepoError->hide();
  QSizePolicy errorPolicy = ui.rcloneUpdateRepoError->sizePolicy();
  errorPolicy.setRetainSizeWhenHidden(true);
  ui.rcloneUpdateRepoError->setSizePolicy(errorPolicy);
  ui.rcloneTestResult->setMinimumHeight(fontMetrics().height() * 2);

// dark mode option for all systems but latest macOS
// on macOS Mojave or newer dark mode is managed by OS
#if defined(Q_OS_MACOS)
  QString sysInfo = QSysInfo::productVersion();
  if (sysInfo == "10.9" || sysInfo == "10.10" || sysInfo == "10.11" ||
      sysInfo == "10.12" || sysInfo == "10.13") {
  } else {
    ui.darkMode->hide();
    // ui.darkMode_info->hide();
  }
#endif

  // images as tooltips - one picture tells more...
  ui.cb_textandicon->setToolTip(
      tr("<img src=':media/images/tooltips/textandicon.png'>"));
  ui.cb_icononly->setToolTip(
      tr("<img src=':media/images/tooltips/icononly.png'>"));
  ui.cb_textonly->setToolTip(
      tr("<img src=':media/images/tooltips/textonly.png'>"));
  ui.cb_icons_colour_black->setToolTip(
      tr("<img src=':media/images/tooltips/iconsblack.png'>"));
  ui.cb_icons_colour_white->setToolTip(
      tr("<img src=':media/images/tooltips/iconswhite.png'>"));
  ui.cb_longList->setToolTip(
      tr("<img src=':media/images/tooltips/listlong.png'>"));
  ui.cb_list->setToolTip(tr("<img src=':media/images/tooltips/listwrap.png'>"));
  ui.cb_tiles->setToolTip(tr("<img src=':media/images/tooltips/tiles.png'>"));

  auto settings = GetSettings();

  // set minimumWidth based on font size
  int fontsize = 0;
  fontsize = (settings->value("Settings/fontSize").toInt());

  setMinimumWidth(minimumWidth() + (fontsize * 30));

  // lock vertical resizing
  resize(0, 0);
  adjustSize();
  resize(0, 0);
  setMaximumHeight(this->height());

  ui.rclone->setFocus(Qt::FocusReason::OtherFocusReason);

  QObject::connect(ui.rcloneBrowse, &QPushButton::clicked, this, [=]() {
    QString rclone = QFileDialog::getOpenFileName(
        this, "Select rclone executable", ui.rclone->text());
    if (rclone.isEmpty()) {
      return;
    }

    if (!QFileInfo(rclone).isExecutable()) {
      QMessageBox::critical(
          this, "Error",
          QString("File\n\n %1\n\n is not executable.").arg(rclone));
      return;
    }

    if (QFileInfo(rclone) == QFileInfo(qApp->applicationFilePath())) {
      QMessageBox::critical(this, "Error",
                            "You selected Rclone Browser executable!\nPlease "
                            "select rclone executable instead.");
      return;
    }

    ui.rclone->setText(rclone);
  });

  QObject::connect(ui.rcloneConfBrowse, &QPushButton::clicked, this, [=]() {
    QString rcloneConf = QFileDialog::getOpenFileName(
        this, "Select .rclone.conf location", ui.rcloneConf->text());
    if (rcloneConf.isEmpty()) {
      return;
    }

    ui.rcloneConf->setText(rcloneConf);
  });

  QObject::connect(ui.streamBrowse, &QPushButton::clicked, this, [=]() {
    QString stream = QFileDialog::getOpenFileName(
        this, "Select player for streaming", ui.stream->text());
    if (stream.isEmpty()) {
      return;
    }
    ui.stream->setText("\"" + stream + "\"" + " -");
  });

  QObject::connect(
      ui.defaultDownloadDirBrowse, &QPushButton::clicked, this, [=]() {
        QString defaultDownloadDir = QFileDialog::getExistingDirectory(
            this, "Select default download directory",
            ui.defaultDownloadDir->text());

        if (defaultDownloadDir.isEmpty()) {
          return;
        }

        ui.defaultDownloadDir->setText(defaultDownloadDir);
      });

  QObject::connect(
      ui.defaultUploadDirBrowse, &QPushButton::clicked, this, [=]() {
        QString defaultUploadDir = QFileDialog::getExistingDirectory(
            this, "Select default upload directory",
            ui.defaultUploadDir->text());

        if (defaultUploadDir.isEmpty()) {
          return;
        }

        ui.defaultUploadDir->setText(defaultUploadDir);
      });

  QObject::connect(ui.queueScriptBrowse, &QPushButton::clicked, this, [=]() {
    QString queueScript = QFileDialog::getOpenFileName(this, "Select script",
                                                       ui.queueScript->text());
    if (queueScript.isEmpty()) {
      return;
    }

    if (!QFileInfo(queueScript).isExecutable()) {
      QMessageBox::critical(
          this, "Error",
          QString("File\n\n %1\n\n is not executable.").arg(queueScript));
      return;
    }

    if (QFileInfo(queueScript) == QFileInfo(qApp->applicationFilePath())) {
      QMessageBox::critical(this, "Error",
                            "You selected RcloneBrowser executable!\nPlease "
                            "select your script executable instead.");
      return;
    }

    ui.queueScript->setText("\"" + queueScript + "\"");
  });

  QObject::connect(
      ui.transferOnScriptBrowse, &QPushButton::clicked, this, [=]() {
        QString transferOnScript = QFileDialog::getOpenFileName(
            this, "Select script", ui.transferOnScript->text());
        if (transferOnScript.isEmpty()) {
          return;
        }

        if (!QFileInfo(transferOnScript).isExecutable()) {
          QMessageBox::critical(this, "Error",
                                QString("File\n\n %1\n\n is not executable.")
                                    .arg(transferOnScript));
          return;
        }

        if (QFileInfo(transferOnScript) ==
            QFileInfo(qApp->applicationFilePath())) {
          QMessageBox::critical(
              this, "Error",
              "You selected RcloneBrowser executable!\nPlease "
              "select your script executable instead.");
          return;
        }
        ui.transferOnScript->setText("\"" + transferOnScript + "\"");
      });

  QObject::connect(
      ui.transferOffScriptBrowse, &QPushButton::clicked, this, [=]() {
        QString transferOffScript = QFileDialog::getOpenFileName(
            this, "Select script", ui.transferOffScript->text());
        if (transferOffScript.isEmpty()) {
          return;
        }

        if (!QFileInfo(transferOffScript).isExecutable()) {
          QMessageBox::critical(this, "Error",
                                QString("File\n\n %1\n\n is not executable.")
                                    .arg(transferOffScript));
          return;
        }

        if (QFileInfo(transferOffScript) ==
            QFileInfo(qApp->applicationFilePath())) {
          QMessageBox::critical(
              this, "Error",
              "You selected RcloneBrowser executable!\nPlease "
              "select your script executable instead.");
          return;
        }

        ui.transferOffScript->setText("\"" + transferOffScript + "\"");
      });

  QObject::connect(ui.closeToTray, &QCheckBox::clicked, this, [=]() {
    if (ui.closeToTray->isChecked()) {
      ui.startMinimisedToTray->setDisabled(false);
    } else {
      ui.startMinimisedToTray->setChecked(false);
      ui.startMinimisedToTray->setDisabled(true);
    }
  });

  ui.rclone->setText(
      QDir::toNativeSeparators(settings->value("Settings/rclone").toString()));
  ui.rcloneConf->setText(QDir::toNativeSeparators(
      settings->value("Settings/rcloneConf").toString()));
  ui.stream->setText(settings->value("Settings/stream").toString());
  ui.terminalCommand->setText(
      settings->value("Settings/terminalCommand").toString());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
  // the Windows and macOS launchers use their own terminal: no such setting
  ui.terminalCommandLabel->hide();
  ui.terminalCommand->hide();
#endif

#if defined(Q_OS_OPENBSD) || defined(Q_OS_NETBSD)
  ui.mount->setText(
      settings
          ->value("Settings/mount",
                  "* mount is not supported by rclone on this system *")
          .toString());
  ui.mount->setDisabled(true);
#else
  ui.mount->setText(settings->value("Settings/mount").toString());
#endif
  ui.serve->setText(defaultServeOptions());

  ui.defaultDownloadDir->setText(QDir::toNativeSeparators(
      settings->value("Settings/defaultDownloadDir").toString()));
  ui.defaultUploadDir->setText(QDir::toNativeSeparators(
      settings->value("Settings/defaultUploadDir").toString()));
  ui.defaultDownloadOptions->setText(
      settings->value("Settings/defaultDownloadOptions").toString());
  ui.defaultUploadOptions->setText(
      settings->value("Settings/defaultUploadOptions").toString());
  ui.defaultRcloneOptions->setText(
      settings->value("Settings/defaultRcloneOptions").toString());

  ui.checkRcloneBrowserUpdates->setChecked(
      settings->value("Settings/checkRcloneBrowserUpdates", true).toBool());
  ui.checkRcloneUpdates->setChecked(
      settings->value("Settings/checkRcloneUpdates", true).toBool());

  // custom rclone release repository for the update check
  auto validateUpdateRepo = [this]() {
    const bool valid =
        isValidRepoSlug(ui.rcloneUpdateRepo->text().trimmed());
    ui.rcloneUpdateRepoError->setVisible(!valid);
    if (QPushButton *ok = ui.buttonBox->button(QDialogButtonBox::Ok)) {
      ok->setEnabled(valid);
    }
  };
  ui.rcloneUpdateRepo->setText(
      settings->value("Settings/rcloneUpdateRepo", "rclone/rclone")
          .toString());
  QObject::connect(ui.rcloneUpdateRepo, &QLineEdit::textChanged, this,
                   validateUpdateRepo);
  validateUpdateRepo();

  // run the selected rclone with "version" and report the outcome
  QObject::connect(ui.testRclone, &QPushButton::clicked, this, [this]() {
    ui.testRclone->setEnabled(false);
    ui.rcloneTestResult->setStyleSheet(QString());
    ui.rcloneTestResult->setText("Testing...");

    auto showResult = [this](const QString &text, bool good) {
      ui.rcloneTestResult->setStyleSheet(
          good ? "color: #2ea043;" : "color: #f85149;");
      ui.rcloneTestResult->setText(text);
      ui.testRclone->setEnabled(true);
    };
    // U+2014 as UTF-8 bytes: this source stays ASCII
    const QString dash = QString::fromUtf8(" \xE2\x80\x94 ");

    QProcess *p = new QProcess(this);
    QTimer *timer = new QTimer(p);
    timer->setSingleShot(true);
    auto timedOut = [p]() { return p->property("rbTimedOut").toBool(); };

    QObject::connect(timer, &QTimer::timeout, p, [p]() {
      p->setProperty("rbTimedOut", true);
      p->kill();
    });
    QObject::connect(
        p, &QProcess::errorOccurred, this,
        [p, showResult, timedOut](QProcess::ProcessError error) {
          // a crash or a kill is reported by finished(); only a start
          // failure never gets there
          if (error == QProcess::FailedToStart && !timedOut()) {
            showResult("Cannot run: " + p->errorString(), false);
            p->deleteLater();
          }
        });
    QObject::connect(
        p,
        static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
            &QProcess::finished),
        this,
        [p, showResult, timedOut, dash](int code, QProcess::ExitStatus status) {
          if (timedOut()) {
            showResult("Cannot run: timed out after 10 s", false);
          } else if (status != QProcess::NormalExit) {
            showResult("Cannot run: " + p->errorString(), false);
          } else if (code != 0) {
            const QString err = QString::fromUtf8(p->readAllStandardError())
                                    .section('\n', 0, 0)
                                    .trimmed();
            showResult("Cannot run: " + (err.isEmpty()
                                             ? QString("exit code %1").arg(code)
                                             : err),
                       false);
          } else {
            const QString out =
                QString::fromUtf8(p->readAllStandardOutput()).trimmed();
            const QString line = out.section('\n', 0, 0).trimmed();
            if (isSupportedRclone(RcloneVersion::fromVersionOutput(out))) {
              showResult(line + dash + "OK", true);
            } else {
              showResult(line + dash + "requires 1.75.0 or newer", false);
            }
          }
          p->deleteLater();
        });

    ApplyRcloneEnvironment(p);
    timer->start(10000);
    p->start(ui.rclone->text().trimmed(), QStringList() << "version",
             QIODevice::ReadOnly);
  });

  if (QSystemTrayIcon::isSystemTrayAvailable()) {
    ui.alwaysShowInTray->setChecked(
        settings->value("Settings/alwaysShowInTray", false).toBool());
    ui.closeToTray->setChecked(
        settings->value("Settings/closeToTray", false).toBool());
    ui.startMinimisedToTray->setChecked(
        settings->value("Settings/startMinimisedToTray", false).toBool());

    if (!(settings->value("Settings/closeToTray", false).toBool())) {
      ui.startMinimisedToTray->setChecked(false);
      ui.startMinimisedToTray->setDisabled(true);
    }

    ui.notifyFinishedTransfers->setChecked(
        settings->value("Settings/notifyFinishedTransfers", true).toBool());
  } else {
    ui.alwaysShowInTray->setChecked(false);
    ui.alwaysShowInTray->setDisabled(true);
    ui.closeToTray->setChecked(false);
    ui.closeToTray->setDisabled(true);
    ui.startMinimisedToTray->setChecked(false);
    ui.startMinimisedToTray->setDisabled(true);
    ui.notifyFinishedTransfers->setChecked(false);
    ui.notifyFinishedTransfers->setDisabled(true);
  }
  ui.cb_soundNotif->setChecked(
      settings->value("Settings/soundNotif", true).toBool());

  const JobLogSettings jobLogs = jobLogSettings();
  ui.cb_jobLogs->setChecked(jobLogs.enabled);
  ui.sb_jobLogsKeepDays->setValue(jobLogs.keepDays);
  QObject::connect(ui.pb_openJobLogs, &QPushButton::clicked, this, [this]() {
    const QString dir = jobLogDir();
    if (!QDir().mkpath(dir) ||
        !QDesktopServices::openUrl(QUrl::fromLocalFile(dir))) {
      QMessageBox::warning(this, tr("Job logs"),
                           tr("Cannot open the folder %1")
                               .arg(QDir::toNativeSeparators(dir)));
    }
  });

  ui.showFolderIcons->setChecked(
      settings->value("Settings/showFolderIcons", true).toBool());
  ui.showFileIcons->setChecked(
      settings->value("Settings/showFileIcons", true).toBool());
  ui.rowColors->setChecked(
      settings->value("Settings/rowColors", false).toBool());
  ui.showHidden->setChecked(
      settings->value("Settings/showHidden", true).toBool());

  ui.darkMode->setChecked(settings->value("Settings/darkMode", true).toBool());

  ui.rememberLastOptions->setChecked(
      settings->value("Settings/rememberLastOptions", true).toBool());

  ui.confirmTaskRun->setChecked(
      settings->value("Settings/confirmTaskRun", true).toBool());

  if ((settings->value("Settings/buttonStyle").toString()) == "icononly") {
    ui.cb_icononly->setChecked(true);
  } else {
    if (settings->value("Settings/buttonStyle").toString() == "textonly") {
      ui.cb_textonly->setChecked(true);
    } else {
      ui.cb_textandicon->setChecked(true);
    }
  }

  if ((settings->value("Settings/iconsLayout").toString()) == "list") {
    ui.cb_list->setChecked(true);
  } else {
    if ((settings->value("Settings/iconsLayout").toString()) == "tiles") {
      ui.cb_tiles->setChecked(true);
    } else {
      ui.cb_longList->setChecked(true);
    }
  }

  if ((settings->value("Settings/iconsColour").toString()) == "white") {
    ui.cb_icons_colour_white->setChecked(true);
  } else {
    ui.cb_icons_colour_black->setChecked(true);
  }

  QString fontSize = settings->value("Settings/fontSize").toString();
  if (fontSize == "9") {
    ui.cb_font_9->setChecked(true);
  } else {
    if (fontSize == "8") {
      ui.cb_font_8->setChecked(true);
    } else {
      if (fontSize == "7") {
        ui.cb_font_7->setChecked(true);
      } else {
        if (fontSize == "6") {
          ui.cb_font_6->setChecked(true);
        } else {
          if (fontSize == "5") {
            ui.cb_font_5->setChecked(true);
          } else {
            if (fontSize == "4") {
              ui.cb_font_4->setChecked(true);
            } else {
              if (fontSize == "3") {
                ui.cb_font_3->setChecked(true);
              } else {
                if (fontSize == "2") {
                  ui.cb_font_2->setChecked(true);
                } else {
                  if (fontSize == "1") {
                    ui.cb_font_1->setChecked(true);
                  } else {
                    ui.cb_font_0->setChecked(true);
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  QString buttonSize = settings->value("Settings/buttonSize").toString();
  if (buttonSize == "4") {
    ui.cb_button_4->setChecked(true);
  } else {
    if (buttonSize == "3") {
      ui.cb_button_3->setChecked(true);
    } else {
      if (buttonSize == "2") {
        ui.cb_button_2->setChecked(true);
      } else {
        if (buttonSize == "1") {
          ui.cb_button_1->setChecked(true);
        } else {
          ui.cb_button_0->setChecked(true);
        }
      }
    }
  }

  ui.le_remote_icon_scale->setText(QString::number(
      RemotesIconScaleFromSetting(
          settings->value("Settings/iconSize").toString()),
      'f', 1));

  ui.cb_hide_tasks->setChecked(
      settings->value("Settings/hideTasksTab", false).toBool());
  ui.cb_hide_queue->setChecked(
      settings->value("Settings/hideQueueTab", false).toBool());
  ui.cb_hide_scheduler->setChecked(
      settings->value("Settings/hideSchedulerTab", false).toBool());
  ui.hideRemoteIcons->setChecked(
      settings->value("Settings/hideRemoteIcons", false).toBool());

  ui.info_2->setText(
      "See rclone <a "
      "href=\"https://github.com/rclone/rclone/blob/master/docs/content/"
      "faq.md#can-i-use-rclone-with-an-http-proxy\">FAQ</a> for details.");
  ui.info_2->setTextFormat(Qt::RichText);
  ui.info_2->setTextInteractionFlags(Qt::TextBrowserInteraction);
  ui.info_2->setOpenExternalLinks(true);

  if (settings->value("Settings/useProxy").toBool()) {
    ui.useProxy->setChecked(true);
  } else {
    ui.useSystemSettings->setChecked(true);
  }
  ui.http_proxy->setText(settings->value("Settings/http_proxy").toString());
  ui.https_proxy->setText(settings->value("Settings/https_proxy").toString());
  ui.no_proxy->setText(settings->value("Settings/no_proxy").toString());

  ui.cb_preemptiveLoading->setChecked(
      settings->value("Settings/preemptiveLoading", true).toBool());
  if ((settings->value("Settings/preemptiveLoadingLevel").toString()) == "2") {
    ui.rb_preemptiveLoading_2->setChecked(true);
  } else {
    if (settings->value("Settings/preemptiveLoadingLevel").toString() == "1") {
      ui.rb_preemptiveLoading_1->setChecked(true);
    } else {
      ui.rb_preemptiveLoading_0->setChecked(true);
    }
  }

  ui.queueScript->setText(QDir::toNativeSeparators(
      settings->value("Settings/queueScript").toString()));
  ui.transferOnScript->setText(QDir::toNativeSeparators(
      settings->value("Settings/transferOnScript").toString()));
  ui.transferOffScript->setText(QDir::toNativeSeparators(
      settings->value("Settings/transferOffScript").toString()));

  ui.queueScriptRun->setChecked(
      settings->value("Settings/queueScriptRun", true).toBool());
  ui.jobStartScriptRun->setChecked(
      settings->value("Settings/jobStartScriptRun", true).toBool());
  ui.jobLastFinishedScriptRun->setChecked(
      settings->value("Settings/jobLastFinishedScriptRun", true).toBool());

  if (ui.queueScript->text().trimmed().isEmpty()) {
    ui.queueScriptRun->setEnabled(false);
  } else {
    ui.queueScriptRun->setEnabled(true);
  }
  if (ui.transferOnScript->text().trimmed().isEmpty()) {
    ui.jobStartScriptRun->setEnabled(false);
  } else {
    ui.jobStartScriptRun->setEnabled(true);
  }
  if (ui.transferOffScript->text().trimmed().isEmpty()) {
    ui.jobLastFinishedScriptRun->setEnabled(false);
  } else {
    ui.jobLastFinishedScriptRun->setEnabled(true);
  }

  QObject::connect(ui.queueScript, &QLineEdit::textChanged, this, [=]() {
    if (ui.queueScript->text().trimmed().isEmpty()) {
      ui.queueScriptRun->setEnabled(false);
      ui.queueScriptRun->setChecked(false);
    } else {
      ui.queueScriptRun->setEnabled(true);
    }
  });

  QObject::connect(ui.transferOnScript, &QLineEdit::textChanged, this, [=]() {
    if (ui.transferOnScript->text().trimmed().isEmpty()) {
      ui.jobStartScriptRun->setEnabled(false);
      ui.jobStartScriptRun->setChecked(false);
    } else {
      ui.jobStartScriptRun->setEnabled(true);
    }
  });

  QObject::connect(ui.transferOffScript, &QLineEdit::textChanged, this, [=]() {
    if (ui.transferOffScript->text().trimmed().isEmpty()) {
      ui.jobLastFinishedScriptRun->setEnabled(false);
      ui.jobLastFinishedScriptRun->setChecked(false);
    } else {
      ui.jobLastFinishedScriptRun->setEnabled(true);
    }
  });
}

PreferencesDialog::~PreferencesDialog() {
  // the rclone of the "Test" button
  StopChildProcesses(this);
}

QString PreferencesDialog::getRclone() const {
  return QDir::fromNativeSeparators(ui.rclone->text().trimmed());
}

QString PreferencesDialog::getRcloneConf() const {
  return QDir::fromNativeSeparators(ui.rcloneConf->text().trimmed());
}

QString PreferencesDialog::getTerminalCommand() const {
  return ui.terminalCommand->text();
}

QString PreferencesDialog::getStream() const { return ui.stream->text(); }

QString PreferencesDialog::getMount() const { return ui.mount->text(); }

QString PreferencesDialog::getServe() const { return ui.serve->text(); }

QString PreferencesDialog::getDefaultDownloadDir() const {
  return QDir::fromNativeSeparators(ui.defaultDownloadDir->text());
}

QString PreferencesDialog::getDefaultUploadDir() const {
  return QDir::fromNativeSeparators(ui.defaultUploadDir->text());
}

QString PreferencesDialog::getDefaultDownloadOptions() const {
  return ui.defaultDownloadOptions->text();
}

QString PreferencesDialog::getDefaultUploadOptions() const {
  return ui.defaultUploadOptions->text();
}

QString PreferencesDialog::getDefaultRcloneOptions() const {
  return ui.defaultRcloneOptions->text();
}

bool PreferencesDialog::getCheckRcloneBrowserUpdates() const {
  return ui.checkRcloneBrowserUpdates->isChecked();
}

bool PreferencesDialog::getCheckRcloneUpdates() const {
  return ui.checkRcloneUpdates->isChecked();
}

QString PreferencesDialog::getRcloneUpdateRepo() const {
  return ui.rcloneUpdateRepo->text();
}

bool PreferencesDialog::getAlwaysShowInTray() const {
  return ui.alwaysShowInTray->isChecked();
}

bool PreferencesDialog::getStartMinimisedToTray() const {
  return ui.startMinimisedToTray->isChecked();
}

bool PreferencesDialog::getCloseToTray() const {
  return ui.closeToTray->isChecked();
}

bool PreferencesDialog::getNotifyFinishedTransfers() const {
  return ui.notifyFinishedTransfers->isChecked();
}

bool PreferencesDialog::getSoundNotif() const {
  return ui.cb_soundNotif->isChecked();
}

bool PreferencesDialog::getJobLogs() const {
  return ui.cb_jobLogs->isChecked();
}

int PreferencesDialog::getJobLogsKeepDays() const {
  return ui.sb_jobLogsKeepDays->value();
}

bool PreferencesDialog::getShowFolderIcons() const {
  return ui.showFolderIcons->isChecked();
}

bool PreferencesDialog::getShowFileIcons() const {
  return ui.showFileIcons->isChecked();
}

bool PreferencesDialog::getRowColors() const {
  return ui.rowColors->isChecked();
}

bool PreferencesDialog::getShowHidden() const {
  return ui.showHidden->isChecked();
}

QString PreferencesDialog::getButtonStyle() const {
  if (ui.cb_icononly->isChecked()) {
    return "icononly";
  } else {
    if (ui.cb_textandicon->isChecked()) {
      return "textandicon";
    } else {
      return "textonly";
    }
  }
}

QString PreferencesDialog::getIconsLayout() const {
  if (ui.cb_list->isChecked()) {
    return "list";
  }
  if (ui.cb_longList->isChecked()) {
    return "longlist";
  }
  return "tiles";
}

QString PreferencesDialog::getIconsColour() const {
  if (ui.cb_icons_colour_white->isChecked()) {
    return "white";
  } else {
    return "black";
  }
}

QString PreferencesDialog::getFontSize() const {
  if (ui.cb_font_1->isChecked()) {
    return "1";
  }
  if (ui.cb_font_2->isChecked()) {
    return "2";
  }
  if (ui.cb_font_3->isChecked()) {
    return "3";
  }
  if (ui.cb_font_4->isChecked()) {
    return "4";
  }
  if (ui.cb_font_5->isChecked()) {
    return "5";
  }
  if (ui.cb_font_6->isChecked()) {
    return "6";
  }
  if (ui.cb_font_7->isChecked()) {
    return "7";
  }
  if (ui.cb_font_8->isChecked()) {
    return "8";
  }
  if (ui.cb_font_9->isChecked()) {
    return "9";
  }
  return "0";
}

QString PreferencesDialog::getButtonSize() const {
  if (ui.cb_button_1->isChecked()) {
    return "1";
  }
  if (ui.cb_button_2->isChecked()) {
    return "2";
  }
  if (ui.cb_button_3->isChecked()) {
    return "3";
  }
  if (ui.cb_button_4->isChecked()) {
    return "4";
  }
  return "0";
}

bool PreferencesDialog::getHideTasksTab() const {
  return ui.cb_hide_tasks->isChecked();
}

bool PreferencesDialog::getHideQueueTab() const {
  return ui.cb_hide_queue->isChecked();
}

bool PreferencesDialog::getHideSchedulerTab() const {
  return ui.cb_hide_scheduler->isChecked();
}

bool PreferencesDialog::getHideRemoteIcons() const {
  return ui.hideRemoteIcons->isChecked();
}

QString PreferencesDialog::getIconSize() const {
  // accept both "2.5" and "2,5" whatever the system language is
  QString text = ui.le_remote_icon_scale->text().trimmed();
  text.replace(',', '.');
  bool ok = false;
  double value = text.toDouble(&ok);
  if (!ok) {
    value = 4;
  }
  value = qBound(0.5, value, 20.0);
  return QString::number(value, 'f', 1);
}

QString PreferencesDialog::getHttpProxy() const {
  return ui.http_proxy->text();
}

QString PreferencesDialog::getHttpsProxy() const {
  return ui.https_proxy->text();
}

QString PreferencesDialog::getNoProxy() const { return ui.no_proxy->text(); }

bool PreferencesDialog::getUseProxy() const {
  if (ui.useSystemSettings->isChecked()) {
    return false;
  } else {
    return true;
  }
}

bool PreferencesDialog::getPreemptiveLoading() const {
  return ui.cb_preemptiveLoading->isChecked();
}

bool PreferencesDialog::getDarkMode() const { return ui.darkMode->isChecked(); }

bool PreferencesDialog::getRememberLastOptions() const {
  return ui.rememberLastOptions->isChecked();
}

bool PreferencesDialog::getConfirmTaskRun() const {
  return ui.confirmTaskRun->isChecked();
}

QString PreferencesDialog::getPreemptiveLoadingLevel() const {
  if (ui.rb_preemptiveLoading_2->isChecked()) {
    return "2";
  } else {
    if (ui.rb_preemptiveLoading_1->isChecked()) {
      return "1";
    } else {
      return "0";
    }
  }
}

QString PreferencesDialog::getQueueScript() const {
  return ui.queueScript->text();
}

QString PreferencesDialog::getTransferOnScript() const {
  return ui.transferOnScript->text();
}

QString PreferencesDialog::getTransferOffScript() const {
  return ui.transferOffScript->text();
}

bool PreferencesDialog::getQueueScriptRun() const {
  return ui.queueScriptRun->isChecked();
}

bool PreferencesDialog::getJobStartScriptRun() const {
  return ui.jobStartScriptRun->isChecked();
}

bool PreferencesDialog::getJobLastFinishedScriptRun() const {
  return ui.jobLastFinishedScriptRun->isChecked();
}
