#pragma once
#include <QtCore>
#include <optional>

QString formatBytes(qint64 n);                         // "0 B", "1.500 KiB", "-" when negative
QString formatRate(double bps);                        // formatBytes(round(bps)) + "/s"
QString formatDuration(std::optional<qint64> seconds); // "1h2m3s", "-" for nullopt/negative
// formatDuration() with the time of the end, "1m30s (21:55)"; the day is added
// when it is not the day of `now`.
QString formatEta(std::optional<qint64> seconds, const QDateTime &now);

QString formatElapsed(double seconds);                 // formatDuration(qint64(seconds))
QString formatPercent(qint64 part, qint64 total);      // "-" when total <= 0, else 0..100 "%"
QString formatNiceSize(qint64 size);                   // "" when negative (unknown), "0".."9" as-is, else "10239", "10 K", "1024 M"

// How a job ended, for startFinishHtml.
enum class JobOutcome { Running, Ok, Failed };
// "Started: <date>   Finished: <date>" as rich text for the job, mount and
// stream rows: "Started" in green; "Finished" in green when the job ended well,
// in red when it failed or was stopped, uncoloured while it runs (the finish
// date is then empty). Dates are "ddd, dd/MMM/yyyy HH:mm:ss t" in English.
QString startFinishHtml(const QDateTime &start, const QDateTime &finish,
                        JobOutcome outcome);
