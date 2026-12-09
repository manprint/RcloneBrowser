#pragma once
#include <QtCore>

#include "rclone_log.h"

// The options of a serve: "Default serve options" in the preferences followed
// by the serve dialog's "Extra options", written as on the command line of
// `rclone serve <type>`. Every serve runs inside the one private rcd, so they
// cannot reach rclone as flags of their own process:
// - the options of the serve type, the VFS and proxy options, the global
//   options and the filters become flat parameters of serve/start (rclone
//   1.75+: "--dir-cache-time 1m" -> "dir_cache_time": "1m"); rclone answers
//   an option the serve does not know with "unknown parameters: ...";
// - the log level and the stats options act on the serve's output in the Jobs
//   tab (rcd has one log for all serves and prints no stats);
// - the other logging options (log file, JSON log, syslog, progress, colour)
//   belong to the shared backend and are ignored.

// What the serve's output in the Jobs tab does with the logging options.
// The defaults are what a serve without options shows: every line the backend
// logs (it runs at INFO), no stats.
struct ServeOutputOptions {
  // rclone's lines below this level are not shown (DEBUG also raises the
  // backend's level while the serve runs)
  RcloneLogLevel logLevel = RcloneLogLevel::Info;
  qint64 statsMs = 0; // --stats; 0 = no stats lines
  bool statsOneLine = false;
  bool statsOneLineDate = false;
  // Go layout, rclone's default
  QString statsOneLineDateFormat = QStringLiteral("2006/01/02 15:04:05 - ");
  bool statsBits = false; // --stats-unit bits
  RcloneLogLevel statsLogLevel = RcloneLogLevel::Info;
};

struct ServeOptions {
  QJsonObject params;        // flat serve/start parameters
  ServeOutputOptions output; // logLevel NOTICE when no level option is given
  QStringList ignored;       // tokens dropped, as typed ("--x value" for pairs)
  QString error;             // the first token that cannot be used; "" if none
};

// The default of "Default serve options".
extern const QLatin1String kDefaultServeOptions;

// The "Default serve options" of the preferences (Settings/serve), or
// kDefaultServeOptions when they were never saved.
QString defaultServeOptions();

// The mount's rule: lines, then words outside double quotes; the quotes are
// removed ("--a \"b c\"" gives "--a", "b c"). Empty words are dropped.
QStringList splitServeOptions(const QString &text);

// Turns the tokens into serve/start parameters and output options (see the top
// of this file). "--name value" and "--name=value" give the string "value", a
// "--name" followed by another option or by nothing the JSON true, a repeated
// name an array of strings. Refused, with `error` set: a word that is not an
// option nor the value of one, a short option other than -v, -vv, -vvv, -q and
// -P, the dialog's own fields (--type, --fs, --addr, --user, --pass), the
// credentials (--auth-key, --webui-secret, --rc-user, --rc-pass: they would be
// saved in clear text), parameters starting with '_', an invalid --log-level,
// --stats-log-level, --stats or --stats-unit.
ServeOptions parseServeOptions(const QStringList &tokens);

// "5s", "1m30s", "500ms", "1.5h", "2d" (fs.Duration units), a bare number of
// seconds, or "off": milliseconds (0 for "off"); nullopt when invalid.
std::optional<qint64> parseServeDurationMs(const QString &text);

// A Go time layout ("2006/01/02 15:04:05 - ") as a QDateTime format: 2006,
// 06, Jan, 01, Mon, 02, 15, 03, 04, 05, .000 and PM are converted, any other
// character is literal.
QString goLayoutToQtFormat(const QString &layout);

// The serve's traffic in rclone's stats format (fs/accounting StatsInfo
// String): one line with --stats-one-line ("          0 B / 0 B, -, 0 B/s,
// ETA -"), else the block that starts with "Transferred:". `s` holds the
// serve's share of the backend's stats, `elapsedMs` the time since it started.
QString serveStatsText(const RcloneStats &s, const ServeOutputOptions &o,
                       qint64 elapsedMs, const QDateTime &now);

// `current` minus `baseline` for the counters (bytes, transfers, checks,
// errors, ...); speed, ETA, the error flags and the transfers in progress are
// `current`'s.
RcloneStats serveStatsDelta(const RcloneStats &current,
                            const RcloneStats &baseline);
