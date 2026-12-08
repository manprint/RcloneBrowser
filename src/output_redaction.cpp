#include "output_redaction.h"

#include <algorithm>

namespace {

const QString kMask = QStringLiteral("***");

// A value as rclone prints it: a Go %q string, or a bare word.
#define RB_VALUE R"((?:"(?:[^"\\]|\\.)*"|\S*))"
#define RB_ENV_NAME R"(([A-Za-z0-9_]+))"

// Replaces the capture `valueGroup` of every match of `rx` whose capture
// `nameGroup` is a credential variable.
QString maskCaptures(const QString &line, const QRegularExpression &rx,
                     int valueGroup, int nameGroup) {
  QList<QPair<qsizetype, qsizetype>> ranges;
  QRegularExpressionMatchIterator it = rx.globalMatch(line);
  while (it.hasNext()) {
    const QRegularExpressionMatch m = it.next();
    if (isCredentialEnvName(m.captured(nameGroup)) &&
        m.capturedLength(valueGroup) > 0) {
      ranges.append(
          qMakePair(m.capturedStart(valueGroup), m.capturedLength(valueGroup)));
    }
  }
  QString out = line;
  // from the end, so the earlier positions stay valid
  for (auto r = ranges.crbegin(); r != ranges.crend(); ++r) {
    out.replace(r->first, r->second, kMask);
  }
  return out;
}

QString redactLine(QString line, const QStringList &secrets) {
  for (const QString &secret : secrets) {
    line.replace(secret, kMask);
  }
  if (!line.contains(QLatin1String("environment variable"))) {
    return line;
  }

  // "... from environment variable NAME=VALUE" (flags, and rclone's error
  // for a value it cannot use)
  static const QRegularExpression envValue(
      QStringLiteral("environment variable " RB_ENV_NAME "=(" RB_VALUE ")"));
  // "Setting --flag VALUE from environment variable NAME..."
  static const QRegularExpression flagValue(QStringLiteral(
      "Setting --[A-Za-z0-9_-]+ (" RB_VALUE
      ") from environment variable " RB_ENV_NAME));
  // backend options: "Setting key=VALUE for \"remote\" from environment
  // variable NAME", "Setting prefix key=VALUE from environment variable NAME",
  // "Setting key=VALUE for prefix from environment variable NAME"
  static const QRegularExpression optionValue(QStringLiteral(
      R"(Setting (?:\S+ )?[A-Za-z0-9_-]+=()" RB_VALUE
      R"()(?: for (?:"(?:[^"\\]|\\.)*"|\S+))? from environment variable )" RB_ENV_NAME));

  line = maskCaptures(line, envValue, 2, 1);
  line = maskCaptures(line, flagValue, 1, 2);
  line = maskCaptures(line, optionValue, 1, 2);
  return line;
}

#undef RB_VALUE
#undef RB_ENV_NAME

} // namespace

bool isCredentialEnvName(const QString &name) {
  static const QRegularExpression rx(
      QStringLiteral("PASS|SECRET|TOKEN|KEY|CREDENTIAL|AUTH|COOKIE|SESSION|"
                     "SIGNATURE|PRIVATE|BEARER|SAS|RC_USER"),
      QRegularExpression::CaseInsensitiveOption);
  return rx.match(name).hasMatch();
}

QString redactOutput(const QString &text, const QStringList &secrets) {
  QStringList usable;
  for (const QString &secret : secrets) {
    if (secret.size() >= kMinSecretLength && !usable.contains(secret)) {
      usable.append(secret);
    }
  }
  std::sort(usable.begin(), usable.end(),
            [](const QString &a, const QString &b) {
              return a.size() > b.size();
            });

  if (usable.isEmpty() &&
      !text.contains(QLatin1String("environment variable"))) {
    return text;
  }

  QStringList lines = text.split(QLatin1Char('\n'));
  for (QString &line : lines) {
    line = redactLine(line, usable);
  }
  return lines.join(QLatin1Char('\n'));
}
