#include "common.hpp"

#include <qstandardpaths.h>

namespace caelestia::shell::config {

using Qt::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcConfig, "caelestia.config", QtInfoMsg)

QString configDir() {
    // As the QML and the `caelestia` tool find it: XDG_CONFIG_HOME where set,
    // which is also what keeps test runs out of the real settings.
    const QString chosen = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (chosen.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) : chosen)
           + u"/caelestia"_s;
}

QString monitorConfigDir() {
    return configDir() + u"/monitors"_s;
}

} // namespace caelestia::shell::config
