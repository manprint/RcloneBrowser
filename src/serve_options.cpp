#include "serve_options.h"

#include "rclone_format.h"
#include "utils.h"

const QLatin1String
    kDefaultServeOptions("--stats 5s --stats-one-line --log-level INFO");

QString defaultServeOptions() {
  return GetSettings()
      ->value(QStringLiteral("Settings/serve"), QString(kDefaultServeOptions))
      .toString();
}

QStringList splitServeOptions(const QString &text) {
  static const QRegularExpression outsideQuotes(
      QStringLiteral(" (?=[^\"]*(\"[^\"]*\"[^\"]*)*$)"));
  QStringList out;
  const QStringList lines = text.split(QLatin1Char('\n'));
  for (const QString &rawLine : lines) {
    const QString line = rawLine.trimmed();
    if (line.isEmpty()) {
      continue;
    }
    const QStringList words = line.split(outsideQuotes);
    for (QString word : words) {
      word.remove(QLatin1Char('"'));
      if (!word.trimmed().isEmpty()) {
        out << word;
      }
    }
  }
  return out;
}

std::optional<qint64> parseServeDurationMs(const QString &text) {
  const QString t = text.trimmed();
  if (t == QLatin1String("off")) {
    return 0;
  }
  bool isNumber = false;
  const double seconds = t.toDouble(&isNumber);
  if (isNumber) {
    return seconds < 0 ? std::nullopt
                       : std::optional<qint64>(qRound64(seconds * 1000));
  }
  static const QRegularExpression part(QString::fromUtf8(
      "([0-9]+(?:\\.[0-9]+)?)(ns|us|µs|ms|s|m|h|d|w|M|y)"));
  static const QRegularExpression whole(QString::fromUtf8(
      "^(?:[0-9]+(?:\\.[0-9]+)?(?:ns|us|µs|ms|s|m|h|d|w|M|y))+$"));
  if (!whole.match(t).hasMatch()) {
    return std::nullopt;
  }
  static const QHash<QString, double> unitMs = {
      {QStringLiteral("ns"), 1e-6},
      {QStringLiteral("us"), 1e-3},
      {QString::fromUtf8("µs"), 1e-3},
      {QStringLiteral("ms"), 1.0},
      {QStringLiteral("s"), 1000.0},
      {QStringLiteral("m"), 60.0 * 1000},
      {QStringLiteral("h"), 3600.0 * 1000},
      {QStringLiteral("d"), 86400.0 * 1000},
      {QStringLiteral("w"), 7 * 86400.0 * 1000},
      {QStringLiteral("M"), 30 * 86400.0 * 1000},
      {QStringLiteral("y"), 365 * 86400.0 * 1000}};
  double ms = 0;
  auto it = part.globalMatch(t);
  while (it.hasNext()) {
    const auto m = it.next();
    ms += m.captured(1).toDouble() * unitMs.value(m.captured(2));
  }
  return qRound64(ms);
}

namespace {

// Logging options of the shared backend: ignored.
const QSet<QString> &ignoredBoolOptions() {
  static const QSet<QString> names = {
      QStringLiteral("progress"),       QStringLiteral("progress-terminal-title"),
      QStringLiteral("use-json-log"),   QStringLiteral("syslog"),
      QStringLiteral("log-systemd"),    QStringLiteral("log-file-compress")};
  return names;
}

const QSet<QString> &ignoredValueOptions() {
  static const QSet<QString> names = {
      QStringLiteral("log-file"),
      QStringLiteral("log-format"),
      QStringLiteral("syslog-facility"),
      QStringLiteral("log-file-max-age"),
      QStringLiteral("log-file-max-backups"),
      QStringLiteral("log-file-max-size"),
      QStringLiteral("stats-file-name-length"),
      QStringLiteral("color"),
      QStringLiteral("windows-event-log-level")};
  return names;
}

// Options of the output: bool ones take an optional "=value".
const QSet<QString> &outputBoolOptions() {
  static const QSet<QString> names = {QStringLiteral("stats-one-line"),
                                      QStringLiteral("stats-one-line-date"),
                                      QStringLiteral("quiet"),
                                      QStringLiteral("verbose")};
  return names;
}

const QSet<QString> &outputValueOptions() {
  static const QSet<QString> names = {
      QStringLiteral("log-level"), QStringLiteral("stats"),
      QStringLiteral("stats-log-level"),
      QStringLiteral("stats-one-line-date-format"),
      QStringLiteral("stats-unit")};
  return names;
}

// The dialog's own fields and the credentials (never saved in clear text).
const QSet<QString> &refusedOptions() {
  static const QSet<QString> names = {
      QStringLiteral("type"),     QStringLiteral("fs"),
      QStringLiteral("addr"),     QStringLiteral("user"),
      QStringLiteral("pass"),     QStringLiteral("auth-key"),
      QStringLiteral("webui-secret"), QStringLiteral("rc-user"),
      QStringLiteral("rc-pass")};
  return names;
}

// A token that is the value of the option before it: not an option, or a
// negative number ("-1").
bool isValueToken(const QString &token) {
  static const QRegularExpression negative(
      QStringLiteral("^-[0-9]+(\\.[0-9]+)?[A-Za-z]*$"));
  return !token.startsWith(QLatin1Char('-')) || negative.match(token).hasMatch();
}

bool parseBool(const QString &value, bool *ok) {
  const QString v = value.trimmed().toLower();
  *ok = true;
  if (v == QLatin1String("true") || v == QLatin1String("1") ||
      v == QLatin1String("t")) {
    return true;
  }
  if (v == QLatin1String("false") || v == QLatin1String("0") ||
      v == QLatin1String("f")) {
    return false;
  }
  *ok = false;
  return false;
}

std::optional<RcloneLogLevel> parseLevel(const QString &value) {
  const RcloneLogLevel l = parseRcloneLevel(value.trimmed());
  if (l == RcloneLogLevel::Unknown) {
    return std::nullopt;
  }
  return l;
}

} // namespace

ServeOptions parseServeOptions(const QStringList &tokens) {
  ServeOptions o;
  o.output.logLevel = RcloneLogLevel::Notice; // rclone's default
  int verbosity = 0;
  bool quiet = false;
  bool levelGiven = false;
  QMap<QString, QJsonArray> repeated; // name -> every value given
  QStringList order;                  // names in their first order

  auto fail = [&o](const QString &text) {
    if (o.error.isEmpty()) {
      o.error = text;
    }
  };

  for (int i = 0; i < tokens.size() && o.error.isEmpty(); ++i) {
    const QString &tok = tokens.at(i);
    if (tok == QLatin1String("-v") || tok == QLatin1String("-vv") ||
        tok == QLatin1String("-vvv")) {
      verbosity += int(tok.size()) - 1;
      continue;
    }
    if (tok == QLatin1String("-q")) {
      quiet = true;
      continue;
    }
    if (tok == QLatin1String("-P")) {
      o.ignored << tok;
      continue;
    }
    if (!tok.startsWith(QLatin1String("--")) || tok.size() < 3) {
      fail(tok.startsWith(QLatin1Char('-')) && !tok.startsWith(QLatin1String("--"))
               ? QStringLiteral("%1: use the long form of the option").arg(tok)
               : QStringLiteral("%1: not an option").arg(tok));
      break;
    }
    const qsizetype eq = tok.indexOf(QLatin1Char('='));
    const QString name = (eq > 0 ? tok.left(eq) : tok).mid(2);
    const bool hasInline = eq > 0;
    const QString inlineValue = hasInline ? tok.mid(eq + 1) : QString();
    // the value of an option that needs one: inline or the next token
    auto takeValue = [&](QString *value, QString *typed) {
      if (hasInline) {
        *value = inlineValue;
        *typed = tok;
        return true;
      }
      if (i + 1 < tokens.size() && isValueToken(tokens.at(i + 1))) {
        *value = tokens.at(i + 1);
        *typed = tok + QLatin1Char(' ') + *value;
        ++i;
        return true;
      }
      return false;
    };

    if (name.isEmpty() || name.startsWith(QLatin1Char('_')) ||
        refusedOptions().contains(name)) {
      if (name == QLatin1String("addr")) {
        fail(QStringLiteral("--addr: use the Address field"));
      } else if (name == QLatin1String("user") ||
                 name == QLatin1String("pass")) {
        fail(QStringLiteral("--%1: use the User and Password fields").arg(name));
      } else if (name == QLatin1String("type") || name == QLatin1String("fs")) {
        fail(QStringLiteral("--%1: set by the dialog").arg(name));
      } else if (name.isEmpty() || name.startsWith(QLatin1Char('_'))) {
        fail(QStringLiteral("%1: not an option").arg(tok));
      } else {
        fail(QStringLiteral("--%1: credentials are not allowed here, they would "
                            "be saved in clear text")
                 .arg(name));
      }
      break;
    }

    if (ignoredBoolOptions().contains(name)) {
      o.ignored << tok;
      continue;
    }
    if (ignoredValueOptions().contains(name)) {
      QString value, typed;
      o.ignored << (takeValue(&value, &typed) ? typed : tok);
      continue;
    }

    if (outputBoolOptions().contains(name)) {
      bool on = true;
      if (hasInline) {
        bool ok = false;
        if (name == QLatin1String("verbose")) {
          const int n = inlineValue.toInt(&ok);
          if (!ok || n < 0) {
            fail(QStringLiteral("%1: invalid value").arg(tok));
            break;
          }
          verbosity = qMax(verbosity, n);
          continue;
        }
        on = parseBool(inlineValue, &ok);
        if (!ok) {
          fail(QStringLiteral("%1: invalid value").arg(tok));
          break;
        }
      }
      if (name == QLatin1String("verbose")) {
        ++verbosity;
      } else if (name == QLatin1String("quiet")) {
        quiet = on;
      } else if (name == QLatin1String("stats-one-line")) {
        o.output.statsOneLine = on;
      } else {
        o.output.statsOneLineDate = on;
      }
      continue;
    }

    if (outputValueOptions().contains(name)) {
      QString value, typed;
      if (!takeValue(&value, &typed)) {
        fail(QStringLiteral("%1: needs a value").arg(tok));
        break;
      }
      if (name == QLatin1String("log-level") ||
          name == QLatin1String("stats-log-level")) {
        const auto level = parseLevel(value);
        if (!level) {
          fail(QStringLiteral("%1: invalid log level (DEBUG, INFO, NOTICE or "
                              "ERROR)")
                   .arg(typed));
          break;
        }
        if (name == QLatin1String("log-level")) {
          o.output.logLevel = *level;
          levelGiven = true;
        } else {
          o.output.statsLogLevel = *level;
        }
      } else if (name == QLatin1String("stats")) {
        const auto ms = parseServeDurationMs(value);
        if (!ms) {
          fail(QStringLiteral("%1: invalid duration").arg(typed));
          break;
        }
        // the backend is asked for its stats at most once a second
        o.output.statsMs = *ms <= 0 ? 0 : qMax<qint64>(*ms, 1000);
      } else if (name == QLatin1String("stats-unit")) {
        const QString unit = value.trimmed().toLower();
        if (unit != QLatin1String("bits") && unit != QLatin1String("bytes")) {
          fail(QStringLiteral("%1: bits or bytes").arg(typed));
          break;
        }
        o.output.statsBits = unit == QLatin1String("bits");
      } else {
        o.output.statsOneLineDateFormat = value;
      }
      continue;
    }

    // everything else goes to rclone, which knows its options
    const QString key = QString(name).replace(QLatin1Char('-'), QLatin1Char('_'));
    QString value, typed;
    QJsonValue v = true;
    if (takeValue(&value, &typed)) {
      v = value;
    }
    if (!repeated.contains(key)) {
      order << key;
    }
    repeated[key].append(v);
  }

  for (const QString &key : std::as_const(order)) {
    const QJsonArray values = repeated.value(key);
    if (values.size() == 1) {
      o.params.insert(key, values.first());
      continue;
    }
    // a repeated option (--exclude a --exclude b): all its values, as strings
    QJsonArray strings;
    for (const QJsonValue &v : values) {
      strings.append(v.isBool() ? QStringLiteral("true") : v.toString());
    }
    o.params.insert(key, strings);
  }

  if (!levelGiven) {
    if (verbosity >= 2) {
      o.output.logLevel = RcloneLogLevel::Debug;
    } else if (verbosity == 1) {
      o.output.logLevel = RcloneLogLevel::Info;
    } else if (quiet) {
      o.output.logLevel = RcloneLogLevel::Error;
    }
  }
  if (!o.error.isEmpty()) {
    o.params = QJsonObject();
  }
  return o;
}

QString goLayoutToQtFormat(const QString &layout) {
  static const QList<QPair<QString, QString>> tokens = {
      {QStringLiteral("2006"), QStringLiteral("yyyy")},
      {QStringLiteral(".000"), QStringLiteral(".zzz")},
      {QStringLiteral("Jan"), QStringLiteral("MMM")},
      {QStringLiteral("Mon"), QStringLiteral("ddd")},
      {QStringLiteral("PM"), QStringLiteral("AP")},
      {QStringLiteral("06"), QStringLiteral("yy")},
      {QStringLiteral("01"), QStringLiteral("MM")},
      {QStringLiteral("02"), QStringLiteral("dd")},
      {QStringLiteral("15"), QStringLiteral("HH")},
      {QStringLiteral("03"), QStringLiteral("hh")},
      {QStringLiteral("04"), QStringLiteral("mm")},
      {QStringLiteral("05"), QStringLiteral("ss")}};
  QString out;
  QString literal;
  auto flush = [&]() {
    if (!literal.isEmpty()) {
      out += QLatin1Char('\'') +
             QString(literal).replace(QLatin1Char('\''), QStringLiteral("''")) +
             QLatin1Char('\'');
      literal.clear();
    }
  };
  for (qsizetype i = 0; i < layout.size();) {
    bool matched = false;
    for (const auto &t : tokens) {
      if (QStringView(layout).mid(i).startsWith(t.first)) {
        flush();
        out += t.second;
        i += t.first.size();
        matched = true;
        break;
      }
    }
    if (!matched) {
      literal += layout.at(i);
      ++i;
    }
  }
  flush();
  return out;
}

RcloneStats serveStatsDelta(const RcloneStats &current,
                            const RcloneStats &baseline) {
  RcloneStats d = current;
  d.bytes = current.bytes - baseline.bytes;
  d.totalBytes = current.totalBytes - baseline.totalBytes;
  d.checks = current.checks - baseline.checks;
  d.totalChecks = current.totalChecks - baseline.totalChecks;
  d.transfers = current.transfers - baseline.transfers;
  d.totalTransfers = current.totalTransfers - baseline.totalTransfers;
  d.errors = current.errors - baseline.errors;
  d.deletes = current.deletes - baseline.deletes;
  d.renames = current.renames - baseline.renames;
  d.listed = current.listed - baseline.listed;
  d.serverSideCopies = current.serverSideCopies - baseline.serverSideCopies;
  d.serverSideMoves = current.serverSideMoves - baseline.serverSideMoves;
  return d;
}

namespace {

QString rate(double bytesPerSecond, bool bits) {
  if (!bits) {
    return formatRate(bytesPerSecond);
  }
  // rclone: SizeSuffix(speed * 8).BitRateUnit(), "8.000 Mibit/s"
  QString r = formatBytes(qRound64(bytesPerSecond * 8));
  r.chop(1); // the "B"
  return r + QStringLiteral("bit/s");
}

QString elapsedText(qint64 ms) {
  const qint64 minutes = ms / 60000;
  QString head;
  if (minutes > 0) {
    head = formatDuration(minutes * 60);
    if (head.endsWith(QLatin1String("m0s"))) {
      head.chop(2);
    }
  }
  return head + QString::number(double(ms % 60000) / 1000.0, 'f', 1);
}

} // namespace

QString serveStatsText(const RcloneStats &s, const ServeOutputOptions &o,
                       qint64 elapsedMs, const QDateTime &now) {
  QString date;
  QString xfr;
  if (o.statsOneLine) {
    if (s.totalTransfers > 0 && !s.transferring.isEmpty()) {
      xfr = QStringLiteral(" (xfr#%1/%2)").arg(s.transfers).arg(s.totalTransfers);
    }
    if (o.statsOneLineDate) {
      date = now.toString(goLayoutToQtFormat(o.statsOneLineDateFormat));
    }
  }
  QString text =
      date +
      QStringLiteral("%1 / %2, %3, %4, ETA %5%6")
          .arg(formatBytes(s.bytes), 13)
          .arg(formatBytes(s.totalBytes), formatPercent(s.bytes, s.totalBytes),
               rate(s.speed, o.statsBits), formatDuration(s.eta), xfr);
  if (o.statsOneLine) {
    return text;
  }
  QStringList lines;
  lines << QStringLiteral("Transferred:   \t") + text;
  if (s.errors != 0) {
    QString details;
    if (s.fatalError) {
      details = QStringLiteral(" (fatal error encountered)");
    } else if (s.retryError) {
      details = QStringLiteral(" (retrying may help)");
    } else {
      details = QStringLiteral(" (no need to retry)");
    }
    lines << QStringLiteral("Errors:        %1%2").arg(s.errors, 10).arg(details);
  }
  if (s.checks != 0 || s.totalChecks != 0 || s.listed != 0) {
    lines << QStringLiteral("Checks:        %1 / %2, %3, Listed %4")
                 .arg(s.checks, 10)
                 .arg(s.totalChecks)
                 .arg(formatPercent(s.checks, s.totalChecks))
                 .arg(s.listed);
  }
  if (s.deletes != 0) {
    lines << QStringLiteral("Deleted:       %1 (files)").arg(s.deletes, 10);
  }
  if (s.renames != 0) {
    lines << QStringLiteral("Renamed:       %1").arg(s.renames, 10);
  }
  if (s.transfers != 0 || s.totalTransfers != 0) {
    lines << QStringLiteral("Transferred:   %1 / %2, %3")
                 .arg(s.transfers, 10)
                 .arg(s.totalTransfers)
                 .arg(formatPercent(s.transfers, s.totalTransfers));
  }
  lines << QStringLiteral("Elapsed time:  %1s").arg(elapsedText(elapsedMs), 10);
  if (!s.transferring.isEmpty()) {
    lines << QStringLiteral("Transferring:");
    for (const RcloneTransferItem &t : s.transferring) {
      // concatenated: a file name may hold "%1"
      lines << QStringLiteral(" * ") + t.name + QLatin1Char(':') +
                   QStringLiteral("%1").arg(t.percentage, 3) +
                   QStringLiteral("% /") + formatBytes(t.size) +
                   QStringLiteral(", ") + rate(t.speed, o.statsBits) +
                   QStringLiteral(", ") + formatDuration(t.eta);
    }
  }
  return lines.join(QLatin1Char('\n'));
}
