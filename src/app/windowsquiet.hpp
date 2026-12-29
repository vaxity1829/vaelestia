#pragma once

#include <qquickitem.h>

namespace app {

// Keeps Windows' "Do not disturb" in step with the shell's own. The shell's
// switch alone silences only the shell's popups, and Windows shows its banners
// beside them. Notifications still collect in both notification centres.
class WindowsQuiet : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool quiet READ quiet WRITE setQuiet NOTIFY quietChanged)

public:
    explicit WindowsQuiet(QQuickItem* parent = nullptr);

    [[nodiscard]] bool quiet() const { return m_quiet; }
    void setQuiet(bool quiet);

signals:
    void quietChanged();

private:
    bool m_quiet = false;
};

// While the shell stands in for Explorer's desktop, Windows' banners stay off
// whatever the switch says: the shell shows its own.
void silenceWindowsBanners(bool on);

} // namespace app
