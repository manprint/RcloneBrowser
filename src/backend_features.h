#pragma once
#include <QtCore>
#include <functional>
#include <optional>

// What the backend of a remote can do, as rclone reports it in the "Features"
// of `rclone backend features remote:` and of rc operations/fsinfo. A remote
// tab uses it to turn off the actions its backend has not got (Public link,
// About, Cleanup) and to offer Dedupe wherever a backend can hold duplicate
// names (not only on Google Drive).
struct BackendFeatures {
  bool about = true;           // "About": rclone about
  bool publicLink = true;      // "PublicLink": rclone link
  bool cleanUp = true;         // "CleanUp": rclone cleanup
  bool duplicateFiles = false; // "DuplicateFiles": rclone dedupe by name
  QStringList hashes;          // "Hashes"
};

// The answer of `rclone backend features` / rc operations/fsinfo: an object
// with a "Features" object. A feature that is not in the answer keeps the
// permissive default above. nullopt when `o` has no "Features" object.
std::optional<BackendFeatures> backendFeaturesFromObject(const QJsonObject &o);
// The same from the JSON text; nullopt when it is not such an object.
std::optional<BackendFeatures> parseBackendFeatures(const QByteArray &json);

// Asks rclone for the features of `remote` ("name", without the colon):
// through the private rcd when it runs and no default rclone options are set
// (as the listings), otherwise with `rclone backend features name:`. `done`
// runs once, later, on `context`'s thread, and not at all when `context` is
// destroyed first; it gets nullopt when rclone could not answer (the caller
// then keeps every action on).
void queryBackendFeatures(
    const QString &remote, QObject *context,
    std::function<void(const std::optional<BackendFeatures> &)> done);
