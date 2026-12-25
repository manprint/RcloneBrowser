#include "serve_widget.h"

#include "utils.h"

namespace {

const char *const kBuiltInTypes[] = {"dlna", "ftp",    "http", "nfs",
                                     "restic", "s3", "sftp", "webdav"};

QStringList builtInTypes() {
  QStringList out;
  for (const char *t : kBuiltInTypes) {
    out << QString::fromLatin1(t);
  }
  return out;
}

// The host part of "host:port", "[v6]:port" or ":port".
QString hostOf(const QString &addr) {
  if (addr.startsWith(QLatin1Char('['))) {
    const qsizetype end = addr.indexOf(QLatin1Char(']'));
    return end < 0 ? addr.mid(1) : addr.mid(1, end - 1);
  }
  if (addr.count(QLatin1Char(':')) > 1) {
    return addr; // a bare IPv6 address
  }
  const qsizetype colon = addr.lastIndexOf(QLatin1Char(':'));
  return colon < 0 ? addr : addr.left(colon);
}

bool isLoopbackAddr(const QString &addr) {
  const QString host = hostOf(addr).toLower();
  return host == QLatin1String("127.0.0.1") ||
         host == QLatin1String("localhost") || host == QLatin1String("::1");
}

// The port of "host:port" or "[v6]:port"; empty when there is none.
QString portOf(const QString &addr) {
  const qsizetype colon = addr.lastIndexOf(QLatin1Char(':'));
  if (colon < 0 || colon < addr.lastIndexOf(QLatin1Char(']'))) {
    return QString();
  }
  return addr.mid(colon + 1);
}

// kWebuiFlavor right after "webdav" when "webdav" is offered.
QStringList withWebuiFlavor(QStringList types) {
  const qsizetype webdav = types.indexOf(QStringLiteral("webdav"));
  if (webdav >= 0 && !types.contains(kWebuiFlavor)) {
    types.insert(webdav + 1, QString(kWebuiFlavor));
  }
  return types;
}

bool matchesDuration(const QString &text) {
  static const QRegularExpression re(QString::fromUtf8(
      "^(off|([0-9]+(\\.[0-9]+)?(ns|us|µs|ms|s|m|h|d|w|M|y))+)$"));
  return re.match(text).hasMatch();
}

bool matchesSize(const QString &text) {
  static const QRegularExpression re(
      QStringLiteral("^(off|[0-9]+(\\.[0-9]+)?([bkMGTPE]i?)?)$"));
  return re.match(text).hasMatch();
}

// split on ',', trim each, drop the empty ones
QStringList parsePublinkPaths(const QString &text) {
  QStringList out;
  const QStringList parts = text.split(QLatin1Char(','));
  for (const QString &part : parts) {
    const QString path = part.trimmed();
    if (!path.isEmpty()) {
      out << path;
    }
  }
  return out;
}

QString webuiKey(const char *goKey) {
  return QStringLiteral("Serve/webui/") + QLatin1String(goKey);
}

void setWarningColor(QLabel *label) {
  QPalette p = label->palette();
  p.setColor(QPalette::WindowText, QColor(217, 119, 6));
  label->setPalette(p);
}

} // namespace

ServeDialog::ServeDialog(const QString &fs, const QStringList &types,
                         QWidget *parent)
    : QDialog(parent), mFs(fs),
      mLastDefaultAddr(serveTypeRules(QString()).defaultAddr) {
  setWindowTitle(tr("Serve"));
  setMinimumWidth(480);

  QLabel *fsLabel = new QLabel(tr("Serve: %1").arg(fs), this);
  fsLabel->setObjectName("fsLabel");
  // a folder name is never markup
  fsLabel->setTextFormat(Qt::PlainText);
  fsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  fsLabel->setWordWrap(true);

  mType = new QComboBox(this);
  mType->setObjectName("type");

  mAddr = new QLineEdit(mLastDefaultAddr, this);
  mAddr->setObjectName("addr");

  mUser = new QLineEdit(this);
  mUser->setObjectName("user");

  mPass = new QLineEdit(this);
  mPass->setObjectName("pass");
  mPass->setEchoMode(QLineEdit::Password);

  mReadOnly = new QCheckBox(tr("Read only"), this);
  mReadOnly->setObjectName("readOnly");
  mReadOnly->setChecked(true);

  mHint = new QLabel(tr("use 0.0.0.0:PORT to expose on the network"), this);
  mHint->setObjectName("hint");
  mHint->setWordWrap(true);

  mWarning = new QLabel(tr("Anyone on your network can reach this serve"), this);
  mWarning->setObjectName("warning");
  mWarning->setWordWrap(true);
  setWarningColor(mWarning);
  mWarning->setVisible(false);

  mProblem = new QLabel(this);
  mProblem->setObjectName("problem");
  mProblem->setTextFormat(Qt::PlainText);
  mProblem->setWordWrap(true);
  setWarningColor(mProblem);
  mProblem->setVisible(false);

  mButtons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

  QFormLayout *form = new QFormLayout;
  form->addRow(tr("Type"), mType);
  form->addRow(tr("Address"), mAddr);
  form->addRow(QString(), mHint);
  form->addRow(QString(), mWarning);
  form->addRow(tr("User"), mUser);
  form->addRow(tr("Password"), mPass);
  form->addRow(QString(), mReadOnly);

  buildWebuiGroup();

  // the fields above in the first tab, the options as on a command line in
  // the second one (as the mount dialog has them)
  mTabs = new QTabWidget(this);
  mTabs->setObjectName("tabs");
  QWidget *general = new QWidget(mTabs);
  general->setObjectName("serveOptions");
  QVBoxLayout *generalLayout = new QVBoxLayout(general);
  generalLayout->addLayout(form);
  generalLayout->addWidget(mWebuiGroup);
  generalLayout->addStretch(1);
  // with the web interface's advanced options the fields are higher than a
  // small screen, which must not push the buttons out of it
  mScroll = new QScrollArea(mTabs);
  mScroll->setObjectName("serveOptionsScroll");
  mScroll->setFrameShape(QFrame::NoFrame);
  mScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  mScroll->setWidgetResizable(true);
  mScroll->setWidget(general);
  // the tab's own background shows through
  mScroll->viewport()->setAutoFillBackground(false);
  general->setAutoFillBackground(false);
  mTabs->addTab(mScroll, tr("Serve options"));
  mTabs->addTab(buildExtraTab(), tr("Extra options"));

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->addWidget(fsLabel);
  layout->addWidget(mTabs);
  layout->addWidget(mProblem);
  layout->addWidget(mButtons);

  loadWebuiSettings();

  setTypes(types.isEmpty() ? builtInTypes() : types);
  loadLastServe();

  connect(mType, &QComboBox::currentTextChanged, this, [this]() {
    applyRules();
    updateWarning();
    updateOk();
    fitHeightLater();
  });
  connect(mAddr, &QLineEdit::textChanged, this, [this]() {
    updateWarning();
    updateOk();
  });
  connect(mUser, &QLineEdit::textChanged, this, [this]() { updateOk(); });
  connect(mExtra, &QPlainTextEdit::textChanged, this, [this]() { updateOk(); });
  connect(mPass, &QLineEdit::textChanged, this, [this]() { updateOk(); });
  for (QLineEdit *edit :
       {mSearchTimeout, mPublinkPaths, mSecret, mTokenExpiry, mResumeDir,
        mResumeRetention, mEditMaxSize, mVfsCacheMaxSize}) {
    connect(edit, &QLineEdit::textChanged, this, [this]() { updateOk(); });
  }
  connect(mVfsCacheMode, &QComboBox::currentTextChanged, this,
          [this]() { updateOk(); });
  connect(mButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(mButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  applyRules();
  updateWarning();
  updateOk();
}

QString ServeDialog::type() const { return mType->currentText().trimmed(); }

ServeParams ServeDialog::params() const {
  const ServeTypeRules rules = serveTypeRules(type());
  ServeParams p;
  p.type = type();
  p.fs = mFs;
  p.addr = mAddr->text().trimmed();
  if (rules.loginAllowed) {
    p.user = mUser->text().trimmed();
    p.pass = mPass->text();
  }
  p.readOnly = rules.readOnlyAllowed && mReadOnly->isChecked();
  if (type() == kWebuiFlavor) {
    p.type = QStringLiteral("webdav");
    p.flavor = QString(kWebuiFlavor);
    p.webui = webuiOptions();
    const QString mode = mVfsCacheMode->currentText();
    if (mode != QLatin1String("off")) {
      p.vfsCacheMode = mode;
      p.vfsCacheMaxSize = mVfsCacheMaxSize->text().trimmed();
    }
  }
  p.optionTokens = optionTokens();
  p.options = parseServeOptions(p.optionTokens);
  return p;
}

QStringList ServeDialog::optionTokens() const {
  return splitServeOptions(mDefaultOptions) +
         splitServeOptions(mExtra->toPlainText());
}

QWidget *ServeDialog::buildExtraTab() {
  QWidget *tab = new QWidget(this);
  tab->setObjectName("extraOptions");

  mDefaultOptions = defaultServeOptions();
  QLabel *defaultsTitle = new QLabel(tr("Default serve options:"), tab);
  defaultsTitle->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
  mDefaultOptionsLabel = new QLabel(tab);
  mDefaultOptionsLabel->setObjectName("defaultServeOptions");
  mDefaultOptionsLabel->setTextFormat(Qt::PlainText);
  mDefaultOptionsLabel->setEnabled(false);
  mDefaultOptionsLabel->setWordWrap(true);
  mDefaultOptionsLabel->setText(
      mDefaultOptions.isEmpty() ? tr("(none)") : mDefaultOptions);
  mDefaultOptionsLabel->setToolTip(tr("Set in preferences:\n\n") +
                                   mDefaultOptions);
  QHBoxLayout *defaults = new QHBoxLayout;
  defaults->addWidget(defaultsTitle);
  defaults->addWidget(mDefaultOptionsLabel, 1);

  mExtra = new QPlainTextEdit(tab);
  mExtra->setObjectName("textExtra");
  mExtra->setPlaceholderText(QStringLiteral("--dir-cache-time 1m\n"
                                            "--vfs-cache-mode full"));
  mExtra->setTabChangesFocus(true);

  QLabel *help = new QLabel(
      tr("<p>The options of <i>rclone serve</i> for this serve, after the "
         "default ones: those of its type, the VFS and filter options and the "
         "global ones (e.g. <tt>--dir-cache-time 1m</tt>, <tt>--exclude "
         "*.tmp</tt>). <tt>--log-level</tt>, <tt>-v</tt>, <tt>-q</tt>, "
         "<tt>--stats</tt>, <tt>--stats-one-line</tt>, "
         "<tt>--stats-one-line-date</tt>, <tt>--stats-unit</tt> and "
         "<tt>--stats-log-level</tt> act on the serve's output in the Jobs "
         "tab; the stats count the traffic of every serve. See rclone's "
         "documentation of <a href=\"https://rclone.org/commands/"
         "rclone_serve/\">serve</a>.</p>"),
      tab);
  // an option is never broken at its hyphens
  help->setText(help->text()
                    .replace(QStringLiteral("<tt>"),
                             QStringLiteral("<span style=\"font-family: "
                                            "monospace; white-space: "
                                            "nowrap\">"))
                    .replace(QStringLiteral("</tt>"), QStringLiteral("</span>")));
  help->setObjectName("extraHelp");
  help->setTextFormat(Qt::RichText);
  help->setWordWrap(true);
  help->setOpenExternalLinks(true);

  mIgnoredOptions = new QLabel(tab);
  mIgnoredOptions->setObjectName("ignoredOptions");
  mIgnoredOptions->setTextFormat(Qt::PlainText);
  mIgnoredOptions->setWordWrap(true);
  mIgnoredOptions->setVisible(false);

  QVBoxLayout *layout = new QVBoxLayout(tab);
  layout->addLayout(defaults);
  layout->addWidget(mExtra, 1);
  layout->addWidget(mIgnoredOptions);
  layout->addWidget(help);
  return tab;
}

WebuiOptions ServeDialog::webuiOptions() const {
  WebuiOptions o;
  o.allowDelete = mAllowDelete->isChecked();
  o.search = mSearch->isChecked();
  o.searchMaxDepth = mSearchMaxDepth->value();
  o.searchMaxResults = mSearchMaxResults->value();
  o.searchTimeout = mSearchTimeout->text().trimmed();
  o.publinkPaths = parsePublinkPaths(mPublinkPaths->text());
  o.secret = mSecret->text();
  o.tokenExpiry = mTokenExpiry->text().trimmed();
  o.resume = mResume->isChecked();
  o.resumeDir = mResumeDir->text().trimmed();
  o.resumeRetention = mResumeRetention->text().trimmed();
  o.playerMaxRetry = mPlayerMaxRetry->value();
  o.playerReconnectInterval = mPlayerReconnectInterval->value();
  o.diskStats = mDiskStats->isChecked();
  o.uploadSettings = mUploadSettings->isChecked();
  o.editMaxSize = mEditMaxSize->text().trimmed();
  o.dirCount = mDirCount->isChecked();
  o.multiZipMax = mMultiZipMax->value();
  return o;
}

void ServeDialog::setWebuiSupport(ServeManager::WebuiSupport support) {
  mWebuiSupport = support;
  // an answer ends a failed check, and Unknown means a new check is running
  mWebuiCheckFailed.clear();
  updateOk();
}

void ServeDialog::setWebuiCheckFailed(const QString &text) {
  mWebuiCheckFailed = text;
  updateOk();
}

void ServeDialog::showEvent(QShowEvent *event) {
  QDialog::showEvent(event);
  fitHeightLater();
}

// Once the layouts have placed what was just shown or hidden.
void ServeDialog::fitHeightLater() {
  QTimer::singleShot(0, this, &ServeDialog::fitHeight);
}

// Grows the dialog until its fields need no scrolling, as far as the screen
// allows. It never shrinks: the size may be the user's own.
void ServeDialog::fitHeight() {
  if (!isVisible()) {
    return;
  }
  QWidget *fields = mScroll->widget();
  // no narrower than the fields, as there is no horizontal scrolling
  mScroll->setMinimumWidth(fields->minimumSizeHint().width() +
                           mScroll->verticalScrollBar()->sizeHint().width());
  layout()->activate();
  const int missing =
      fields->layout()->totalHeightForWidth(mScroll->viewport()->width()) -
      mScroll->viewport()->height();
  if (missing <= 0 || isMaximized() || isFullScreen()) {
    return;
  }
  const QRect available = screen()->availableGeometry();
  const int frame = frameGeometry().height() - height();
  const int height = qMin(this->height() + missing, available.height() - frame);
  if (height <= this->height()) {
    return;
  }
  resize(width(), height);
  const int below = pos().y() + frame + height - (available.bottom() + 1);
  if (below > 0) {
    move(pos().x(), qMax(available.top(), pos().y() - below));
  }
}

void ServeDialog::accept() {
  if (type() == kWebuiFlavor) {
    saveWebuiSettings();
  }
  saveLastServe();
  QDialog::accept();
}

void ServeDialog::setTypes(const QStringList &offered) {
  if (offered.isEmpty()) {
    return;
  }
  const QStringList types = withWebuiFlavor(offered);
  QStringList current;
  for (int i = 0; i < mType->count(); ++i) {
    current << mType->itemText(i);
  }
  if (current == types) {
    return;
  }
  const QString selected = mType->currentText();
  {
    const QSignalBlocker blocker(mType);
    mType->clear();
    mType->addItems(types);
    int index = mType->findText(selected);
    if (index < 0) {
      index = mType->findText(QStringLiteral("http"));
    }
    mType->setCurrentIndex(index < 0 ? 0 : index);
  }
  // the signals were blocked: the rules follow a changed selection here
  if (mType->currentText() != selected) {
    applyRules();
    updateWarning();
    updateOk();
  }
}

void ServeDialog::applyRules() {
  const ServeTypeRules rules = serveTypeRules(type());
  mWebuiGroup->setVisible(type() == kWebuiFlavor);

  if (mAddr->text().trimmed() == mLastDefaultAddr) {
    mAddr->setText(rules.defaultAddr);
  }
  mLastDefaultAddr = rules.defaultAddr;

  QString loginTip;
  if (!rules.loginAllowed) {
    loginTip = type() == QLatin1String("s3")
                   ? tr("s3 is served without access keys (anonymous access)")
                   : tr("nfs and dlna have no login");
    mUser->clear();
    mPass->clear();
  }
  mUser->setEnabled(rules.loginAllowed);
  mPass->setEnabled(rules.loginAllowed);
  mUser->setToolTip(loginTip);
  mPass->setToolTip(loginTip);

  if (!rules.readOnlyAllowed) {
    mReadOnly->setChecked(false);
    mReadOnly->setEnabled(false);
    mReadOnly->setToolTip(tr("restic has no read-only mode"));
  } else {
    if (!mReadOnly->isEnabled()) {
      mReadOnly->setChecked(true);
    }
    mReadOnly->setEnabled(true);
    mReadOnly->setToolTip(QString());
  }
}

void ServeDialog::updateWarning() {
  const QString addr = mAddr->text().trimmed();
  mWarning->setVisible(!addr.isEmpty() && !isLoopbackAddr(addr));
}

void ServeDialog::updateOk() {
  const ServeTypeRules rules = serveTypeRules(type());
  const QString addr = mAddr->text().trimmed();
  QString problem;
  bool ok = !addr.isEmpty();
  if (ok && rules.needsPort && portOf(addr).toUShort() == 0) {
    problem = tr("FTP cannot report a random port; give one");
    ok = false;
  } else if (ok && rules.loginRequired &&
             (mUser->text().trimmed().isEmpty() || mPass->text().isEmpty())) {
    problem = tr("SFTP needs a user name and a password");
    ok = false;
  } else if (ok && rules.loginAllowed && mUser->text().trimmed().isEmpty() &&
             !mPass->text().isEmpty()) {
    // rclone turns the login on only with a user name: a password alone would
    // start an open serve
    problem = tr("A password needs a user name");
    ok = false;
  }
  mVfsCacheMaxSize->setEnabled(mVfsCacheMode->currentText() !=
                               QLatin1String("off"));
  if (type() == kWebuiFlavor) {
    if (mWebuiSupport == ServeManager::WebuiSupport::Yes) {
      mWebuiUnsupported->setVisible(false);
    } else {
      QString text = tr("Checking whether this rclone supports webdav-webui...");
      if (mWebuiSupport == ServeManager::WebuiSupport::No) {
        text = QString(kWebuiUnsupported);
      } else if (!mWebuiCheckFailed.isEmpty()) {
        text = QString(kWebuiCheckFailed) + mWebuiCheckFailed;
      }
      mWebuiUnsupported->setText(text);
      mWebuiUnsupported->setVisible(true);
      ok = false;
    }
    if (problem.isEmpty()) {
      auto *advanced = qobject_cast<QFormLayout *>(mWebuiAdvanced->layout());
      auto rowLabel = [advanced](QLineEdit *edit) {
        QWidget *label = advanced->labelForField(edit);
        return label ? static_cast<QLabel *>(label)->text() : QString();
      };
      for (QLineEdit *edit :
           {mSearchTimeout, mTokenExpiry, mResumeRetention}) {
        if (!matchesDuration(edit->text().trimmed())) {
          problem = tr("Invalid duration: %1").arg(rowLabel(edit));
          break;
        }
      }
      if (problem.isEmpty() && !matchesSize(mEditMaxSize->text().trimmed())) {
        problem = tr("Invalid size: %1").arg(rowLabel(mEditMaxSize));
      }
      const QString cacheMax = mVfsCacheMaxSize->text().trimmed();
      if (problem.isEmpty() && mVfsCacheMaxSize->isEnabled() &&
          !cacheMax.isEmpty() && !matchesSize(cacheMax)) {
        problem = tr("Invalid size: %1").arg(tr("VFS cache max size"));
      }
      if (!problem.isEmpty()) {
        ok = false;
      }
    }
  } else {
    mWebuiUnsupported->setVisible(false);
  }
  // the options: those of the preferences first, they are not editable here
  const ServeOptions defaults =
      parseServeOptions(splitServeOptions(mDefaultOptions));
  const ServeOptions options = parseServeOptions(optionTokens());
  if (!options.error.isEmpty()) {
    if (problem.isEmpty()) {
      problem = defaults.error.isEmpty()
                    ? tr("Extra options: %1").arg(options.error)
                    : tr("Default serve options (Preferences): %1")
                          .arg(defaults.error);
    }
    ok = false;
  }
  mIgnoredOptions->setText(
      tr("Not used, they belong to the backend's log: %1")
          .arg(options.ignored.join(QStringLiteral(", "))));
  mIgnoredOptions->setVisible(options.error.isEmpty() &&
                              !options.ignored.isEmpty());
  mProblem->setText(problem);
  mProblem->setVisible(!problem.isEmpty());
  mButtons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}

void ServeDialog::buildWebuiGroup() {
  mWebuiGroup = new QGroupBox(tr("Web interface"), this);
  mWebuiGroup->setObjectName("webuiGroup");
  mWebuiGroup->setVisible(false);

  const WebuiOptions d;

  mWebuiUnsupported = new QLabel(mWebuiGroup);
  mWebuiUnsupported->setObjectName("webuiUnsupported");
  mWebuiUnsupported->setTextFormat(Qt::PlainText);
  mWebuiUnsupported->setWordWrap(true);
  setWarningColor(mWebuiUnsupported);
  mWebuiUnsupported->setVisible(false);

  auto checkBox = [this](const QString &name, const QString &text,
                         bool value) {
    auto *box = new QCheckBox(text, mWebuiGroup);
    box->setObjectName(name);
    box->setChecked(value);
    return box;
  };
  auto spinBox = [this](const QString &name, int min, int max, int value) {
    auto *spin = new QSpinBox(mWebuiGroup);
    spin->setObjectName(name);
    spin->setRange(min, max);
    spin->setValue(value);
    return spin;
  };
  auto lineEdit = [this](const QString &name, const QString &value) {
    auto *edit = new QLineEdit(value, mWebuiGroup);
    edit->setObjectName(name);
    return edit;
  };

  mAllowDelete = checkBox("webuiAllowDelete",
                          tr("Allow deleting, moving and overwriting"),
                          d.allowDelete);
  mSearch = checkBox("webuiSearch", tr("Search"), d.search);
  mPublinkPaths = lineEdit("webuiPublinkPaths", QString());
  mResume = checkBox("webuiResume", tr("Remember playback positions"),
                     d.resume);
  mDiskStats = checkBox("webuiDiskStats", tr("Disk usage statistics"),
                        d.diskStats);
  mUploadSettings = checkBox("webuiUploadSettings",
                             tr("Concurrent upload settings"),
                             d.uploadSettings);
  mDirCount = checkBox("webuiDirCount",
                       tr("Show the number of entries of folders"),
                       d.dirCount);

  mVfsCacheMode = new QComboBox(mWebuiGroup);
  mVfsCacheMode->setObjectName("vfsCacheMode");
  mVfsCacheMode->addItems({"off", "minimal", "writes", "full"});
  // full is what makes seeking in a video quick on a network remote: without
  // a cache of what was read every seek of the player is a new read there
  mVfsCacheMode->setCurrentText("full");
  QLabel *vfsHint = new QLabel(
      tr("full keeps on disk what is read: seeking in a video served from a "
         "network remote is several times quicker. writes or full is needed "
         "to resume interrupted uploads."),
      mWebuiGroup);
  vfsHint->setObjectName("vfsHint");
  vfsHint->setWordWrap(true);
  mVfsCacheMaxSize = lineEdit("vfsCacheMaxSize", QString());
  mVfsCacheMaxSize->setPlaceholderText(tr("no limit (e.g. 20G)"));
  mVfsCacheMaxSize->setToolTip(
      tr("How much disk space the cache may take. Without a limit it grows "
         "with everything that is read, until a file has not been used for "
         "--vfs-cache-max-age (1 hour)."));

  QFormLayout *basic = new QFormLayout;
  basic->addRow(mAllowDelete);
  basic->addRow(mSearch);
  basic->addRow(tr("Public link paths"), mPublinkPaths);
  basic->addRow(mResume);
  basic->addRow(mDiskStats);
  basic->addRow(mUploadSettings);
  basic->addRow(mDirCount);
  basic->addRow(tr("VFS cache mode"), mVfsCacheMode);
  basic->addRow(tr("VFS cache max size"), mVfsCacheMaxSize);
  basic->addRow(QString(), vfsHint);

  mSearchMaxDepth = spinBox("webuiSearchMaxDepth", 1, 1000, d.searchMaxDepth);
  mSearchMaxResults =
      spinBox("webuiSearchMaxResults", 1, 1000000, d.searchMaxResults);
  mSearchTimeout = lineEdit("webuiSearchTimeout", d.searchTimeout);
  mSecret = lineEdit("webuiSecret", QString());
  mSecret->setEchoMode(QLineEdit::Password);
  mSecret->setToolTip(
      tr("Signs download links and public links. Empty: a new random secret "
         "at every start, so earlier links stop working."));
  mTokenExpiry = lineEdit("webuiTokenExpiry", d.tokenExpiry);
  mResumeDir = lineEdit("webuiResumeDir", QString());
  mResumeDir->setPlaceholderText(tr("rclone cache folder"));
  mResumeRetention = lineEdit("webuiResumeRetention", d.resumeRetention);
  mPlayerMaxRetry = spinBox("webuiPlayerMaxRetry", -1, 10000, d.playerMaxRetry);
  mPlayerMaxRetry->setSpecialValueText(tr("unlimited"));
  mPlayerMaxRetry->setToolTip(
      tr("How many times the player tries to reconnect when the stream "
         "breaks. 0 turns reconnection off."));
  mPlayerReconnectInterval = spinBox("webuiPlayerReconnectInterval", 1, 3600,
                                     d.playerReconnectInterval);
  mEditMaxSize = lineEdit("webuiEditMaxSize", d.editMaxSize);
  mMultiZipMax = spinBox("webuiMultiZipMax", 1, 1000000, d.multiZipMax);

  mWebuiAdvanced = new QWidget(mWebuiGroup);
  mWebuiAdvanced->setObjectName("webuiAdvanced");
  QFormLayout *advanced = new QFormLayout(mWebuiAdvanced);
  advanced->setContentsMargins(0, 0, 0, 0);
  advanced->addRow(tr("Search max depth"), mSearchMaxDepth);
  advanced->addRow(tr("Search max results"), mSearchMaxResults);
  advanced->addRow(tr("Search timeout"), mSearchTimeout);
  advanced->addRow(tr("Secret"), mSecret);
  advanced->addRow(tr("Token expiry"), mTokenExpiry);
  advanced->addRow(tr("Resume folder"), mResumeDir);
  advanced->addRow(tr("Resume retention"), mResumeRetention);
  advanced->addRow(tr("Player max retries"), mPlayerMaxRetry);
  advanced->addRow(tr("Player reconnect interval (s)"),
                   mPlayerReconnectInterval);
  advanced->addRow(tr("Edit max size"), mEditMaxSize);
  advanced->addRow(tr("Multi-zip max files"), mMultiZipMax);
  mWebuiAdvanced->setVisible(false);

  mWebuiAdvancedToggle = new QToolButton(mWebuiGroup);
  mWebuiAdvancedToggle->setObjectName("webuiAdvancedToggle");
  mWebuiAdvancedToggle->setText(tr("Advanced"));
  mWebuiAdvancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  mWebuiAdvancedToggle->setArrowType(Qt::RightArrow);
  mWebuiAdvancedToggle->setCheckable(true);
  mWebuiAdvancedToggle->setAutoRaise(true);
  connect(mWebuiAdvancedToggle, &QToolButton::toggled, this,
          [this](bool open) {
            mWebuiAdvancedToggle->setArrowType(open ? Qt::DownArrow
                                                    : Qt::RightArrow);
            mWebuiAdvanced->setVisible(open);
            fitHeightLater();
          });

  QVBoxLayout *box = new QVBoxLayout(mWebuiGroup);
  box->addWidget(mWebuiUnsupported);
  box->addLayout(basic);
  box->addWidget(mWebuiAdvancedToggle);
  box->addWidget(mWebuiAdvanced);
}

// The 17 remembered option keys (Enabled is the flavor, the secret is never
// remembered, I-2), the VFS cache mode and its size: 19 settings keys.
void ServeDialog::loadWebuiSettings() {
  const auto settings = GetSettings();
  auto flag = [&](const char *key, QCheckBox *box) {
    const QString k = webuiKey(key);
    if (settings->contains(k)) {
      box->setChecked(settings->value(k).toBool());
    }
  };
  auto number = [&](const char *key, QSpinBox *spin) {
    const QString k = webuiKey(key);
    if (settings->contains(k)) {
      spin->setValue(settings->value(k).toInt());
    }
  };
  auto text = [&](const char *key, QLineEdit *edit) {
    const QString k = webuiKey(key);
    if (settings->contains(k)) {
      edit->setText(settings->value(k).toString());
    }
  };
  flag("AllowDelete", mAllowDelete);
  flag("Search", mSearch);
  number("SearchMaxDepth", mSearchMaxDepth);
  number("SearchMaxResults", mSearchMaxResults);
  text("SearchTimeout", mSearchTimeout);
  text("PublinkPaths", mPublinkPaths);
  text("TokenExpiry", mTokenExpiry);
  flag("Resume", mResume);
  text("ResumeDir", mResumeDir);
  text("ResumeRetention", mResumeRetention);
  number("PlayerMaxRetry", mPlayerMaxRetry);
  number("PlayerReconnectInterval", mPlayerReconnectInterval);
  flag("DiskStats", mDiskStats);
  flag("UploadSettings", mUploadSettings);
  text("EditMaxSize", mEditMaxSize);
  flag("DirCount", mDirCount);
  number("MultiZipMax", mMultiZipMax);
  text("VfsCacheMaxSize", mVfsCacheMaxSize);
  const QString mode = settings->value(webuiKey("VfsCacheMode")).toString();
  const int index = mVfsCacheMode->findText(mode);
  if (index >= 0) {
    mVfsCacheMode->setCurrentIndex(index);
  }
}

void ServeDialog::saveWebuiSettings() const {
  const auto settings = GetSettings();
  settings->setValue(webuiKey("AllowDelete"), mAllowDelete->isChecked());
  settings->setValue(webuiKey("Search"), mSearch->isChecked());
  settings->setValue(webuiKey("SearchMaxDepth"), mSearchMaxDepth->value());
  settings->setValue(webuiKey("SearchMaxResults"), mSearchMaxResults->value());
  settings->setValue(webuiKey("SearchTimeout"), mSearchTimeout->text().trimmed());
  settings->setValue(webuiKey("PublinkPaths"), mPublinkPaths->text());
  settings->setValue(webuiKey("TokenExpiry"), mTokenExpiry->text().trimmed());
  settings->setValue(webuiKey("Resume"), mResume->isChecked());
  settings->setValue(webuiKey("ResumeDir"), mResumeDir->text().trimmed());
  settings->setValue(webuiKey("ResumeRetention"),
                     mResumeRetention->text().trimmed());
  settings->setValue(webuiKey("PlayerMaxRetry"), mPlayerMaxRetry->value());
  settings->setValue(webuiKey("PlayerReconnectInterval"),
                     mPlayerReconnectInterval->value());
  settings->setValue(webuiKey("DiskStats"), mDiskStats->isChecked());
  settings->setValue(webuiKey("UploadSettings"), mUploadSettings->isChecked());
  settings->setValue(webuiKey("EditMaxSize"), mEditMaxSize->text().trimmed());
  settings->setValue(webuiKey("DirCount"), mDirCount->isChecked());
  settings->setValue(webuiKey("MultiZipMax"), mMultiZipMax->value());
  settings->setValue(webuiKey("VfsCacheMode"), mVfsCacheMode->currentText());
  settings->setValue(webuiKey("VfsCacheMaxSize"),
                     mVfsCacheMaxSize->text().trimmed());
}

// The choices of the last accepted dialog, with the preference the transfer
// dialogs follow too. The password is never saved (I-2).
void ServeDialog::loadLastServe() {
  const auto settings = GetSettings();
  if (!settings->value("Settings/rememberLastOptions").toBool()) {
    return;
  }
  const int index =
      mType->findText(settings->value("Serve/last/type").toString());
  if (index < 0) {
    return;
  }
  mType->setCurrentIndex(index);
  const ServeTypeRules rules = serveTypeRules(type());
  mLastDefaultAddr = rules.defaultAddr;
  const QString addr = settings->value("Serve/last/addr").toString().trimmed();
  mAddr->setText(addr.isEmpty() ? rules.defaultAddr : addr);
  if (rules.loginAllowed) {
    mUser->setText(settings->value("Serve/last/user").toString());
  }
  mReadOnly->setChecked(settings->value("Serve/last/readOnly", true).toBool());
}

void ServeDialog::saveLastServe() const {
  const auto settings = GetSettings();
  if (!settings->value("Settings/rememberLastOptions").toBool()) {
    return;
  }
  settings->setValue("Serve/last/type", type());
  settings->setValue("Serve/last/addr", mAddr->text().trimmed());
  settings->setValue("Serve/last/user", mUser->text().trimmed());
  settings->setValue("Serve/last/readOnly", mReadOnly->isChecked());
}
