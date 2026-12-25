#include "serve_job_widget.h"
#include "output_redaction.h"
#include "rclone_format.h"
#include "utils.h"

namespace {

// how often the cache of a serve is asked for its uploads
const int kUploadsPollMs = 5000;

QLineEdit *readOnlyLine(const QString &name, QWidget *parent) {
  auto *e = new QLineEdit(parent);
  e->setObjectName(name);
  e->setReadOnly(true);
  return e;
}

QToolButton *iconButton(const QString &name, QWidget *parent) {
  auto *b = new QToolButton(parent);
  b->setObjectName(name);
  b->setStyleSheet("QToolButton { border: 0; }\n"
                   "QToolButton:pressed { border: 4; border-radius: 10px;"
                   " border-style: inset; border-color: rgba(1, 1, 1, 0); }");
  b->setIconSize(QSize(24, 24));
  return b;
}

} // namespace

ServeJobWidget::ServeJobWidget(const ServeEntry &entry,
                               const QString &displayType,
                               const ServeParams &params, QWidget *parent)
    : QWidget(parent), mEntry(entry), mDisplayType(displayType),
      mParams(params) {
  mWhiteIcons = GetSettings()->value("Settings/iconsColour").toString() ==
                QLatin1String("white");

  auto *outer = new QVBoxLayout(this);
  outer->setSpacing(0);

  // top row
  auto *top = new QWidget(this);
  auto *topLayout = new QHBoxLayout(top);
  topLayout->setContentsMargins(0, 0, 0, 0);

  mShowDetails = new QToolButton(top);
  mShowDetails->setObjectName("showDetails");
  mShowDetails->setCheckable(true);
  mShowDetails->setAutoRaise(true);
  mShowDetails->setMinimumWidth(125);
  mShowDetails->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mShowDetails->setIconSize(QSize(24, 24));
  mShowDetails->setIcon(QIcon(iconPath("vrightarrow")));
  mShowDetails->setToolTip("Show details");
  mShowDetails->setStatusTip("Show details");
  topLayout->addWidget(mShowDetails);

  mInfo = readOnlyLine("info", top);
  mInfo->setContextMenuPolicy(Qt::NoContextMenu);
  mInfo->setFrame(false);
  mInfo->setStyleSheet("* { background-color: rgba(0, 0, 0, 0); }");
  topLayout->addWidget(mInfo, 1);

  mCopyUrl = iconButton("copyUrl", top);
  mCopyUrl->setIcon(QIcon(iconPath("copy")));
  mCopyUrl->setToolTip("Copy URL");
  mCopyUrl->setStatusTip("Copy URL");
  topLayout->addWidget(mCopyUrl);

  mOpenBrowser = iconButton("openBrowser", top);
  mOpenBrowser->setIcon(QIcon(iconPath("link")));
  mOpenBrowser->setToolTip("Open in browser");
  mOpenBrowser->setStatusTip("Open in browser");
  topLayout->addWidget(mOpenBrowser);

  mRestart = iconButton("restart", top);
  mRestart->setIcon(QIcon(iconPath("refresh")));
  mRestart->setToolTip("Restart");
  mRestart->setStatusTip("Restart");
  topLayout->addWidget(mRestart);

  mCancel = iconButton("cancel", top);
  mCancel->setIcon(QIcon(iconPath("cancel")));
  topLayout->addWidget(mCancel);

  outer->addWidget(top);

  // details panel
  mDetails = new QWidget(this);
  mDetails->setObjectName("details");
  auto *form = new QFormLayout(mDetails);
  form->setContentsMargins(0, 0, 0, 10);
  mType = readOnlyLine("type", mDetails);
  mSource = readOnlyLine("source", mDetails);
  mUrl = readOnlyLine("url", mDetails);
  mAddress = readOnlyLine("address", mDetails);
  mOptions = readOnlyLine("options", mDetails);
  // rich text: Started and Finished in colour (startFinishHtml)
  mStartFinishInfo = new QLabel(mDetails);
  mStartFinishInfo->setObjectName("le_StartFinishInfo");
  mStartFinishInfo->setTextFormat(Qt::RichText);
  mStartFinishInfo->setContextMenuPolicy(Qt::NoContextMenu);
  mStartFinishInfo->setSizePolicy(QSizePolicy::Ignored,
                                  QSizePolicy::Preferred);
  form->addRow("Type:", mType);
  form->addRow("Source:", mSource);
  form->addRow("URL:", mUrl);
  form->addRow("Address:", mAddress);
  form->addRow("Options:", mOptions);
  form->addRow(QString(), mStartFinishInfo);

  // the serve's lines of the daemon's log, as for a mount
  mShowOutput = new QToolButton(mDetails);
  mShowOutput->setObjectName("showOutput");
  mShowOutput->setStyleSheet("QToolButton { border: 0 }");
  mShowOutput->setText("  Show Output");
  mShowOutput->setCheckable(true);
  mShowOutput->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mShowOutput->setIconSize(QSize(24, 24));
  mShowOutput->setIcon(QIcon(iconPath("vrightarrow")));
  form->addRow(QString(), mShowOutput);

  mOutput = new QPlainTextEdit(mDetails);
  mOutput->setObjectName("output");
  mOutput->setReadOnly(true);
  mOutput->setLineWrapMode(QPlainTextEdit::NoWrap);
  // a long-running serve logs every request: keep the last lines only
  mOutput->setMaximumBlockCount(10000);
  {
    int fontsize = GetSettings()->value("Settings/fontSize").toInt();
#if !defined(Q_OS_MACOS)
    fontsize--;
#endif
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(font.pointSize() + fontsize);
    mOutput->setFont(font);
  }
  mOutput->setVisible(false);
  form->addRow(mOutput);
  mDetails->setVisible(false);
  outer->addWidget(mDetails);

  mMessage = new QLabel(this);
  mMessage->setObjectName("message");
  mMessage->setTextFormat(Qt::PlainText);
  mMessage->setWordWrap(true);
  mMessage->setVisible(false);
  outer->addWidget(mMessage);

  mStatsTimer = new QTimer(this);
  mStatsTimer->setObjectName("statsTimer");
  QObject::connect(mStatsTimer, &QTimer::timeout, this,
                   [this]() { emit statsRequested(); });

  mUploadsTimer = new QTimer(this);
  mUploadsTimer->setObjectName("uploadsTimer");
  mUploadsTimer->setInterval(kUploadsPollMs);
  QObject::connect(mUploadsTimer, &QTimer::timeout, this,
                   [this]() { emit uploadsRequested(); });

  QObject::connect(mShowDetails, &QToolButton::toggled, this,
                   [this](bool checked) {
                     mDetails->setVisible(checked);
                     mShowDetails->setIcon(QIcon(
                         iconPath(checked ? "vdownarrow" : "vrightarrow")));
                   });

  QObject::connect(mShowOutput, &QToolButton::toggled, this,
                   [this](bool checked) {
                     mOutput->setVisible(checked);
                     mShowOutput->setIcon(QIcon(
                         iconPath(checked ? "vdownarrow" : "vrightarrow")));
                   });

  QObject::connect(mCopyUrl, &QToolButton::clicked, this, [this]() {
    QGuiApplication::clipboard()->setText(serveUrl(mEntry));
  });

  QObject::connect(mOpenBrowser, &QToolButton::clicked, this, [this]() {
    emit openUrlRequested(QUrl(serveBrowserUrl(mEntry)));
  });

  QObject::connect(mRestart, &QToolButton::clicked, this,
                   [this]() { emit restartRequested(); });

  QObject::connect(mCancel, &QToolButton::clicked, this,
                   [this]() { askStop(); });

  applyDisplayType();
  applyEntry();
  applyState();
  updateStartFinishInfo();
}

ServeLogTarget ServeJobWidget::logTarget() const {
  ServeLogTarget t;
  t.id = mEntry.id;
  t.type = mParams.type.isEmpty() ? mEntry.type : mParams.type;
  // after a restart the old address may belong to another serve by now
  t.addr = mEntry.id.isEmpty() ? QString() : mEntry.addr;
  return t;
}

void ServeJobWidget::appendRcloneLog(const RcloneLogEvent &event) {
  // as rclone with --log-level: the levels below are not written
  if (event.kind == RcloneLogEvent::Kind::Log &&
      event.level != RcloneLogLevel::Unknown &&
      int(event.level) < int(mParams.options.output.logLevel)) {
    return;
  }
  mOutput->appendPlainText(
      redactOutput(renderRcloneLogEvent(event), {mParams.user, mParams.pass}));
}

void ServeJobWidget::appendStats(const RcloneStats &stats) {
  if (mState != State::Serving || mParams.options.output.statsMs <= 0) {
    return;
  }
  // the stats of another serve or of a reset can go below the baseline
  if (!mHaveStatsBaseline || stats.bytes < mStatsBaseline.bytes ||
      stats.transfers < mStatsBaseline.transfers ||
      stats.totalBytes < mStatsBaseline.totalBytes) {
    mStatsBaseline = stats;
    mHaveStatsBaseline = true;
    return;
  }
  // an idle serve: rclone repeats the same line at every interval, which fills
  // the output and pushes the lines that matter out of it
  if (mHaveLastStats && stats.bytes == mLastStats.bytes &&
      stats.totalBytes == mLastStats.totalBytes &&
      stats.transfers == mLastStats.transfers &&
      stats.totalTransfers == mLastStats.totalTransfers &&
      stats.checks == mLastStats.checks && stats.errors == mLastStats.errors &&
      stats.deletes == mLastStats.deletes &&
      stats.renames == mLastStats.renames &&
      stats.transferring.isEmpty() && mLastStats.transferring.isEmpty()) {
    return;
  }
  mLastStats = stats;
  mHaveLastStats = true;
  const QDateTime now = QDateTime::currentDateTime();
  RcloneLogEvent e;
  e.kind = RcloneLogEvent::Kind::Log;
  e.time = now;
  e.level = mParams.options.output.statsLogLevel;
  e.msg = serveStatsText(serveStatsDelta(stats, mStatsBaseline),
                         mParams.options.output,
                         mStartDateTime.msecsTo(now), now);
  appendRcloneLog(e);
}

void ServeJobWidget::appendOutput(const QString &line) {
  mOutput->appendPlainText(redactOutput(
      QDateTime::currentDateTime().toString("yyyy/MM/dd HH:mm:ss ") + line,
      {mParams.user, mParams.pass}));
}

QString ServeJobWidget::iconPath(const QString &name) const {
  return ":media/images/qbutton_icons/" + name +
         (mWhiteIcons ? "_inv" : "") + ".png";
}

ServeJobWidget::State ServeJobWidget::state() const { return mState; }

QDateTime ServeJobWidget::getStartDateTime() { return mStartDateTime; }

QString ServeJobWidget::getStatus() {
  switch (mState) {
  case State::Starting:
    return "0_zserve_starting";
  case State::Serving:
    return "0_zserve_serving";
  case State::Finished:
    return "1_zserve_finished";
  case State::Error:
    break;
  }
  return "1_zserve_error";
}

QStringList ServeJobWidget::filterFields() const {
  return {mDisplayType, mEntry.fs, serveUrl(mEntry)};
}

QString ServeJobWidget::serveId() const { return mEntry.id; }

QString ServeJobWidget::fs() const { return mEntry.fs; }

ServeParams ServeJobWidget::params() const { return mParams; }

bool ServeJobWidget::canRestart() const { return !mParams.type.isEmpty(); }

void ServeJobWidget::adoptParams(const ServeParams &p,
                                 const QString &displayType) {
  mParams = p;
  mDisplayType = displayType;
  applyDisplayType();
  applyState();
}

int ServeJobWidget::pendingUploads() const {
  return mState == State::Serving ? mPendingUploads : 0;
}

void ServeJobWidget::setPendingUploads(int files) {
  if (mState != State::Serving || files == mPendingUploads) {
    return;
  }
  mPendingUploads = files;
  applyState();
}

void ServeJobWidget::startStats() {
  mStatsTimer->stop();
  mHaveStatsBaseline = false;
  mHaveLastStats = false;
  // restic has no VFS; an adopted serve may have one, so it is asked
  mUploadsTimer->stop();
  if (mState == State::Serving && !mParams.readOnly &&
      mEntry.type != QLatin1String("restic")) {
    mUploadsTimer->start();
  }
  const qint64 ms = mParams.options.output.statsMs;
  if (mState != State::Serving || ms <= 0) {
    return;
  }
  mStatsTimer->start(int(qMin<qint64>(ms, 24 * 3600 * 1000)));
  emit statsRequested();
}

void ServeJobWidget::markStarting() {
  if (!canRestart() ||
      (mState != State::Finished && mState != State::Error)) {
    return;
  }
  mState = State::Starting;
  isRunning = true;
  mStopping = false;
  mEntry.id.clear();
  mStartDateTime = QDateTime::currentDateTime();
  mFinishDateTime = QDateTime();
  showMessage(QString());
  applyEntry();
  applyState();
  updateStartFinishInfo();
  appendOutput(QStringLiteral("Restarting %1 %2").arg(mDisplayType, mParams.fs));
}

void ServeJobWidget::markRunning(const ServeEntry &e) {
  if (mState != State::Starting && mState != State::Serving) {
    return;
  }
  if (mState == State::Serving && e.id == mEntry.id) {
    // the same serve listed again: only its address may differ
    if (serveUrl(mEntry) != serveUrl(e) || mEntry.addr != e.addr) {
      mEntry.addr = e.addr;
      mEntry.tls = e.tls;
      mEntry.baseUrl = e.baseUrl;
      applyEntry();
    }
    // still listed after a stop request: the stop failed, Stop is usable again
    if (mStopping) {
      mStopping = false;
      applyState();
    }
    return;
  }
  mState = State::Serving;
  isRunning = true;
  mStopping = false;
  mEntry = e;
  mStartDateTime = QDateTime::currentDateTime();
  mFinishDateTime = QDateTime();
  showMessage(QString());
  applyEntry();
  applyState();
  updateStartFinishInfo();
  announceServing();
}

void ServeJobWidget::announceServing() {
  if (mState != State::Serving) {
    return;
  }
  appendOutput(
      QStringLiteral("Serving on %1 (%2)").arg(serveUrl(mEntry), mEntry.id));
  if (!mParams.options.ignored.isEmpty()) {
    appendOutput(QStringLiteral("Options not used (the backend's log is "
                                "shared by every serve): ") +
                 mParams.options.ignored.join(QStringLiteral(", ")));
  }
  startStats();
}

void ServeJobWidget::markFinished(const QString &reason) {
  if (mState != State::Starting && mState != State::Serving) {
    return;
  }
  mState = State::Finished;
  isRunning = false;
  mStopping = false;
  mStatsTimer->stop();
  mUploadsTimer->stop();
  mPendingUploads = 0;
  mFinishDateTime = QDateTime::currentDateTime();
  appendOutput(reason.isEmpty() ? QStringLiteral("Finished") : reason);
  showMessage(reason);
  applyState();
  updateStartFinishInfo();
  emit finished();
}

void ServeJobWidget::markStartFailed(const QString &message) {
  if (mState != State::Starting) {
    return;
  }
  mState = State::Error;
  isRunning = false;
  mStopping = false;
  mStatsTimer->stop();
  mFinishDateTime = QDateTime::currentDateTime();
  appendOutput(QStringLiteral("Start failed: ") + message);
  showMessage(message);
  applyState();
  updateStartFinishInfo();
  emit finished();
}

void ServeJobWidget::askStop() {
  const int files = pendingUploads();
  if (files > 0 && !mStopping) {
    const QPointer<ServeJobWidget> self(this);
    QMessageBox box(
        QMessageBox::Warning, tr("Stop serve"),
        tr("%n file(s) written to this serve are not uploaded yet.\n\nThey stay "
           "in the cache of this computer, and rclone uploads them when the "
           "same remote is served or mounted again with the same cache "
           "options.\n\nDo you want to stop it now?",
           nullptr, files),
        QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    box.setTextFormat(Qt::PlainText);
    // it may have ended while the question was open: cancel() would close it
    if (box.exec() != QMessageBox::Yes || !self ||
        mState != State::Serving) {
      return;
    }
  }
  cancel();
}

void ServeJobWidget::cancel() {
  switch (mState) {
  case State::Serving:
    if (mStopping) {
      return;
    }
    mStopping = true;
    applyState();
    appendOutput(QStringLiteral("Stop requested"));
    emit stopRequested(mEntry.id);
    return;
  case State::Finished:
  case State::Error:
    emit closed();
    return;
  case State::Starting:
    return;
  }
}

void ServeJobWidget::applyDisplayType() {
  mType->setText(mDisplayType);
  mType->setCursorPosition(0);
  mOpenBrowser->setVisible(serveOpensInBrowser(mDisplayType));
  mInfo->setText(mDisplayType + " " + mEntry.fs);
  mInfo->setCursorPosition(0);
  mInfo->setToolTip(mInfo->text());
  mRestart->setVisible(canRestart());
  mOptions->setText(mParams.optionTokens.join(QLatin1Char(' ')));
  mOptions->setCursorPosition(0);
  mOptions->setToolTip(mOptions->text());
}

void ServeJobWidget::applyEntry() {
  mInfo->setText(mDisplayType + " " + mEntry.fs);
  mInfo->setCursorPosition(0);
  mInfo->setToolTip(mInfo->text());
  mSource->setText(mEntry.fs);
  mSource->setCursorPosition(0);
  mUrl->setText(serveUrl(mEntry));
  mUrl->setCursorPosition(0);
  mAddress->setText(mEntry.addr);
  mAddress->setCursorPosition(0);
}

void ServeJobWidget::applyState() {
  const bool serving = mState == State::Serving;
  const bool active = serving || mState == State::Starting;

  QString text;
  QString style;
  switch (mState) {
  case State::Starting:
    text = "  Starting";
    style = "QToolButton { border: 0; color: green; font-weight: bold;}";
    break;
  case State::Serving:
    text = mStopping ? "  Stopping" : "  Serving";
    style = "QToolButton { border: 0; color: green; font-weight: bold;}";
    break;
  case State::Finished:
    text = "  Finished";
    style = mWhiteIcons
                ? "QToolButton { border: 0; font-weight: bold;}"
                : "QToolButton { border: 0; color: black; font-weight: bold;}";
    break;
  case State::Error:
    text = "  Error";
    style = "QToolButton { border: 0; color: red; font-weight: bold;}";
    break;
  }
  mShowDetails->setStyleSheet(style);
  mShowDetails->setText(text);
  const int uploads = pendingUploads();
  const QString detailsTip =
      uploads > 0 ? tr("%n file(s) still to upload", nullptr, uploads)
                  : QStringLiteral("Show details");
  mShowDetails->setToolTip(detailsTip);
  mShowDetails->setStatusTip(detailsTip);
  if (serving && !mStopping) {
    showMessage(uploads > 0 ? detailsTip : QString());
  }

  const QString cancelTip = active ? "Stop" : "Close";
  mCancel->setToolTip(cancelTip);
  mCancel->setStatusTip(cancelTip);
  mCancel->setEnabled(!active || (serving && !mStopping));

  mCopyUrl->setEnabled(serving);
  mOpenBrowser->setEnabled(serving);
  mRestart->setVisible(canRestart());
  mRestart->setEnabled(!active);
}

void ServeJobWidget::updateStartFinishInfo() {
  JobOutcome outcome = JobOutcome::Running;
  if (mState == State::Finished) {
    outcome = JobOutcome::Ok;
  } else if (mState == State::Error) {
    outcome = JobOutcome::Failed;
  }
  mStartFinishInfo->setText(
      startFinishHtml(mStartDateTime, mFinishDateTime, outcome));
}

void ServeJobWidget::showMessage(const QString &text) {
  mMessage->setText(text);
  mMessage->setVisible(!text.isEmpty());
}
