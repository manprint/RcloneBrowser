#include "backend_features.h"

#include "global.h"
#include "rc_client.h"
#include "rclone_daemon.h"
#include "rclone_process.h"
#include "utils.h"

#include <memory>

namespace {

// a remote that never answers (network down, a hung backend) must not keep
// its rclone forever
const int kFeaturesTimeoutMs = 60000;

void readFlag(const QJsonObject &features, const char *name, bool &value) {
  const QJsonValue v = features.value(QLatin1String(name));
  if (v.isBool()) {
    value = v.toBool();
  }
}

} // namespace

std::optional<BackendFeatures> backendFeaturesFromObject(const QJsonObject &o) {
  const QJsonValue featuresV = o.value(QStringLiteral("Features"));
  if (!featuresV.isObject()) {
    return std::nullopt;
  }
  const QJsonObject features = featuresV.toObject();
  BackendFeatures f;
  readFlag(features, "About", f.about);
  readFlag(features, "PublicLink", f.publicLink);
  readFlag(features, "CleanUp", f.cleanUp);
  readFlag(features, "DuplicateFiles", f.duplicateFiles);
  for (const QJsonValue &h : o.value(QStringLiteral("Hashes")).toArray()) {
    if (h.isString()) {
      f.hashes.append(h.toString());
    }
  }
  return f;
}

std::optional<BackendFeatures> parseBackendFeatures(const QByteArray &json) {
  QJsonParseError error;
  const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
  if (error.error != QJsonParseError::NoError || !doc.isObject()) {
    return std::nullopt;
  }
  return backendFeaturesFromObject(doc.object());
}

void queryBackendFeatures(
    const QString &remote, QObject *context,
    std::function<void(const std::optional<BackendFeatures> &)> done) {
  const QStringList defaultOptions =
      GetDefaultOptionsList("defaultRcloneOptions");
  const bool useRc = global.daemon &&
                     global.daemon->state() == RcloneDaemon::State::Running &&
                     defaultOptions.isEmpty();
  if (useRc) {
    global.daemon->client()->call(
        QStringLiteral("operations/fsinfo"),
        QJsonObject{{QStringLiteral("fs"), remote + QLatin1Char(':')}}, context,
        [done](const RcReply &reply) {
          done(reply.ok ? backendFeaturesFromObject(reply.result)
                        : std::nullopt);
        },
        kFeaturesTimeoutMs);
    return;
  }

  auto *process = new QProcess(context);
  process->setProcessChannelMode(QProcess::SeparateChannels);
  auto answered = std::make_shared<bool>(false);
  auto finish = [=](const std::optional<BackendFeatures> &features) {
    if (*answered) {
      return;
    }
    *answered = true;
    process->deleteLater();
    done(features);
  };

  QObject::connect(
      process,
      static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(
          &QProcess::finished),
      context, [=](int code, QProcess::ExitStatus status) {
        finish(code == 0 && status == QProcess::NormalExit
                   ? parseBackendFeatures(process->readAllStandardOutput())
                   : std::nullopt);
      });
  // a process that cannot be started never emits finished(); the error can
  // come from inside start()
  QObject::connect(process, &QProcess::errorOccurred, context,
                   [=](QProcess::ProcessError error) {
                     if (error == QProcess::FailedToStart) {
                       QTimer::singleShot(0, context,
                                          [=]() { finish(std::nullopt); });
                     }
                   });
  QTimer::singleShot(kFeaturesTimeoutMs, process, [process]() {
    if (process->state() != QProcess::NotRunning) {
      process->kill();
    }
  });

  ApplyRcloneEnvironment(process);
  process->start(GetRclone(),
                 QStringList{QStringLiteral("backend"),
                             QStringLiteral("features"),
                             remote + QLatin1Char(':')}
                     << GetRcloneConf() << defaultOptions,
                 QIODevice::ReadOnly);
}
