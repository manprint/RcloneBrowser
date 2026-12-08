#pragma once
#include <QtCore>

// Masks credentials in rclone (or mount script) output before it is shown in a
// job, mount, stream or progress window, or written to a log file.
//
// - Every value of `secrets` that is at least kMinSecretLength characters long
//   is replaced by "***" wherever it appears (the longest first, so that a
//   secret holding another one is never left half masked). Shorter values are
//   ignored: masking them would garble file names.
// - rclone 1.75 and 1.76 echo, at -vv, the values they take from the
//   environment, credentials included:
//     Setting --rc-pass "x" from environment variable RCLONE_RC_PASS="x"
//     Setting pass="x" for "remote" from environment variable RCLONE_CONFIG_REMOTE_PASS
//   When the variable names a credential (PASS, SECRET, TOKEN, KEY, ...; see
//   isCredentialEnvName) its value is masked in both places.
//
// `text` may hold several lines; each is handled on its own.
QString redactOutput(const QString &text, const QStringList &secrets = {});

// True for an environment variable name whose value is a credential:
// RCLONE_RC_PASS, RCLONE_S3_SECRET_ACCESS_KEY, RCLONE_CONFIG_X_TOKEN, ...
bool isCredentialEnvName(const QString &name);

inline constexpr int kMinSecretLength = 6;
