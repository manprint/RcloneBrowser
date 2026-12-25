#include "rclone_format.h"

#include <limits>

QString formatBytes(qint64 n) {
  if (n < 0) {
    return QStringLiteral("-");
  }
  if (n < 1024) {
    return QString::number(n) + QStringLiteral(" B");
  }
  static const char *const units[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
  double v = double(n) / 1024.0;
  int u = 0;
  while (v >= 1024.0 && u < 5) {
    v /= 1024.0;
    ++u;
  }
  return QString::number(v, 'f', 3) + QLatin1Char(' ') +
         QLatin1String(units[u]);
}

QString formatRate(double bps) {
  return formatBytes(qRound64(bps)) + QStringLiteral("/s");
}

QString formatDuration(std::optional<qint64> seconds) {
  if (!seconds || *seconds < 0) {
    return QStringLiteral("-");
  }
  qint64 s = *seconds;
  const qint64 d = s / 86400;
  s %= 86400;
  const qint64 h = s / 3600;
  s %= 3600;
  const qint64 m = s / 60;
  s %= 60;
  QString r;
  if (d > 0) {
    r += QString::number(d) + QLatin1Char('d');
  }
  if (d > 0 || h > 0) {
    r += QString::number(h) + QLatin1Char('h');
  }
  if (d > 0 || h > 0 || m > 0) {
    r += QString::number(m) + QLatin1Char('m');
  }
  r += QString::number(s) + QLatin1Char('s');
  return r;
}

QString formatEta(std::optional<qint64> seconds, const QDateTime &now) {
  const QString left = formatDuration(seconds);
  // rclone answers with centuries when almost nothing moves
  constexpr qint64 kMaxSeconds = 365 * qint64(86400);
  if (!seconds || *seconds <= 0 || *seconds > kMaxSeconds) {
    return left;
  }
  const QDateTime end = now.addSecs(*seconds);
  const QLocale locale;
  QString when = locale.toString(end.time(), QLocale::ShortFormat);
  if (end.date() != now.date()) {
    when = locale.toString(end.date(), QLocale::ShortFormat) +
           QLatin1Char(' ') + when;
  }
  return left + QStringLiteral(" (") + when + QLatin1Char(')');
}

QString formatElapsed(double seconds) {
  return formatDuration(qint64(seconds));
}

QString formatNiceSize(qint64 size) {
  if (size < 0) {
    return QString();
  }
  if (size < 10) {
    return QString::number(size);
  }
  // Largest unit with size >= 10 * base. quint64 keeps 10 * 2^60 from overflowing.
  static const char prefix[] = " KMGTPE";
  const quint64 u = quint64(size);
  for (int i = int(sizeof(prefix)) - 2; i >= 0; --i) {
    const quint64 base = quint64(1) << (i * 10);
    if (u >= 10 * base) {
      return QStringLiteral("%1 %2")
          .arg(u / base)
          .arg(QChar(prefix[i]))
          .trimmed();
    }
  }
  return QString::number(size);
}

QString formatPercent(qint64 part, qint64 total) {
  if (total <= 0) {
    return QStringLiteral("-");
  }
  qint64 pct;
  if (part >= total) {
    pct = 100;
  } else if (part <= 0) {
    pct = 0;
  } else if (part > (std::numeric_limits<qint64>::max)() / 100) {  // () guards windows.h max
    pct = qint64(double(part) * 100.0 / double(total));
  } else {
    pct = part * 100 / total;
  }
  return QString::number(qBound(qint64(0), pct, qint64(100))) + QLatin1Char('%');
}

QString startFinishHtml(const QDateTime &start, const QDateTime &finish,
                        JobOutcome outcome) {
  const QLocale english(QLocale::English);
  const QString format = QStringLiteral("ddd, dd/MMM/yyyy HH:mm:ss t");
  const QString started =
      QStringLiteral("<span style=\"color:green;\">Started:&nbsp;&nbsp;") +
      english.toString(start, format).toHtmlEscaped() +
      QStringLiteral("</span>");
  QString finished = QStringLiteral("Finished:&nbsp;&nbsp;") +
                     english.toString(finish, format).toHtmlEscaped();
  if (outcome == JobOutcome::Ok) {
    finished = QStringLiteral("<span style=\"color:green;\">") + finished +
               QStringLiteral("</span>");
  } else if (outcome == JobOutcome::Failed) {
    finished = QStringLiteral("<span style=\"color:red;\">") + finished +
               QStringLiteral("</span>");
  }
  return started + QString(8, QChar(0x00a0)) + finished;
}
