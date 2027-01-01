#pragma once

// Windows implementation of upstream Quickshell's `Quickshell.Wayland` surface.
// Nothing here talks to Wayland: the types exist so upstream QML compiles
// unchanged, and every property maps onto the closest real Win32 behaviour.
//   PanelWindow             frameless top-level window anchored to a screen edge
//   exclusiveZone / exclusionMode   a real appbar (SHAppBarMessage) that
//                           reserves work area, so maximized windows avoid it
//   mask                    hit-tested Region tree; outside it clicks pass
//                           through to the windows below (WS_EX_TRANSPARENT)
//   WlrLayershell.layer     topmost / bottom-most z-order
//   keyboardFocus           WS_EX_NOACTIVATE vs. activatable

#include <qquickwindow.h>
#include <qqmlintegration.h>
#include <qtimer.h>

#include "../qswindow.hpp"
#include "../region.hpp"

namespace qs::shim {

class PanelWindowAnchors : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool top READ top WRITE setTop NOTIFY changed)
    Q_PROPERTY(bool bottom READ bottom WRITE setBottom NOTIFY changed)
    Q_PROPERTY(bool left READ left WRITE setLeft NOTIFY changed)
    Q_PROPERTY(bool right READ right WRITE setRight NOTIFY changed)

public:
    explicit PanelWindowAnchors(QObject* parent = nullptr)
        : QObject(parent) {}

    [[nodiscard]] bool top() const { return m_top; }
    void setTop(bool value) { set(m_top, value); }
    [[nodiscard]] bool bottom() const { return m_bottom; }
    void setBottom(bool value) { set(m_bottom, value); }
    [[nodiscard]] bool left() const { return m_left; }
    void setLeft(bool value) { set(m_left, value); }
    [[nodiscard]] bool right() const { return m_right; }
    void setRight(bool value) { set(m_right, value); }

signals:
    void changed();

private:
    void set(bool& slot, bool value) {
        if (slot == value)
            return;
        slot = value;
        emit changed();
    }

    bool m_top = false;
    bool m_bottom = false;
    bool m_left = false;
    bool m_right = false;
};

class PanelWindowMargins : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int top READ top WRITE setTop NOTIFY changed)
    Q_PROPERTY(int bottom READ bottom WRITE setBottom NOTIFY changed)
    Q_PROPERTY(int left READ left WRITE setLeft NOTIFY changed)
    Q_PROPERTY(int right READ right WRITE setRight NOTIFY changed)

public:
    explicit PanelWindowMargins(QObject* parent = nullptr)
        : QObject(parent) {}

    [[nodiscard]] int top() const { return m_top; }
    void setTop(int value) { set(m_top, value); }
    [[nodiscard]] int bottom() const { return m_bottom; }
    void setBottom(int value) { set(m_bottom, value); }
    [[nodiscard]] int left() const { return m_left; }
    void setLeft(int value) { set(m_left, value); }
    [[nodiscard]] int right() const { return m_right; }
    void setRight(int value) { set(m_right, value); }

signals:
    void changed();

private:
    void set(int& slot, int value) {
        if (slot == value)
            return;
        slot = value;
        emit changed();
    }

    int m_top = 0;
    int m_bottom = 0;
    int m_left = 0;
    int m_right = 0;
};

class ExclusionMode : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ExclusionMode)

public:
    enum Enum : quint8 { Ignore = 0, Auto, Exclusive };
    Q_ENUM(Enum)
};

class WlrLayer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WlrLayer)

public:
    enum Enum : quint8 { Background = 0, Bottom, Top, Overlay };
    Q_ENUM(Enum)
};

class WlrKeyboardFocus : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WlrKeyboardFocus)

public:
    enum Enum : quint8 { None = 0, Exclusive, OnDemand };
    Q_ENUM(Enum)
};

class PanelWindow;

// Attached property (`WlrLayershell.layer: ...`) forwarding onto the window.
class WlrLayershell : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WlrLayershell)
    QML_UNCREATABLE("WlrLayershell is only available as an attached property")
    QML_ATTACHED(WlrLayershell)

    Q_PROPERTY(QString namespace READ namespaceName WRITE setNamespaceName NOTIFY namespaceNameChanged)
    Q_PROPERTY(WlrLayer::Enum layer READ layer WRITE setLayer NOTIFY layerChanged)
    Q_PROPERTY(WlrKeyboardFocus::Enum keyboardFocus READ keyboardFocus WRITE setKeyboardFocus NOTIFY keyboardFocusChanged)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY exclusionModeChanged)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY exclusiveZoneChanged)

public:
    explicit WlrLayershell(QObject* attachedTo);

    static WlrLayershell* qmlAttachedProperties(QObject* object);

    [[nodiscard]] QString namespaceName() const { return m_namespace; }
    void setNamespaceName(const QString& value);
    [[nodiscard]] WlrLayer::Enum layer() const;
    void setLayer(WlrLayer::Enum value);
    [[nodiscard]] WlrKeyboardFocus::Enum keyboardFocus() const;
    void setKeyboardFocus(WlrKeyboardFocus::Enum value);
    [[nodiscard]] ExclusionMode::Enum exclusionMode() const;
    void setExclusionMode(ExclusionMode::Enum value);
    [[nodiscard]] int exclusiveZone() const;
    void setExclusiveZone(int value);

signals:
    void namespaceNameChanged();
    void layerChanged();
    void keyboardFocusChanged();
    void exclusionModeChanged();
    void exclusiveZoneChanged();

private:
    PanelWindow* window() const;

    QObject* m_attachedTo;
    QString m_namespace;
};

// The window type upstream QML instantiates (through StyledWindow).
class PanelWindow : public QsWindow {
    Q_OBJECT
    QML_NAMED_ELEMENT(PanelWindow)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(PanelWindowAnchors* anchors READ anchors CONSTANT)
    Q_PROPERTY(PanelWindowMargins* margins READ margins CONSTANT)
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY exclusiveZoneChanged)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY exclusionModeChanged)
    Q_PROPERTY(Region* mask READ mask WRITE setMask NOTIFY maskChanged)
    Q_PROPERTY(WlrLayer::Enum layer READ layer WRITE setLayer NOTIFY layerChanged)
    Q_PROPERTY(WlrKeyboardFocus::Enum keyboardFocus READ keyboardFocus WRITE setKeyboardFocus NOTIFY keyboardFocusChanged)
    Q_PROPERTY(bool aboveWindows READ aboveWindows WRITE setAboveWindows NOTIFY aboveWindowsChanged)
    Q_PROPERTY(bool focusable READ focusable WRITE setFocusable NOTIFY focusableChanged)
    Q_PROPERTY(bool clickThrough READ clickThrough NOTIFY clickThroughChanged)

public:
    explicit PanelWindow(QWindow* parent = nullptr);
    ~PanelWindow() override;

    [[nodiscard]] QString name() const;
    void setName(const QString& name);
    [[nodiscard]] PanelWindowAnchors* anchors() const;
    [[nodiscard]] PanelWindowMargins* margins() const;
    [[nodiscard]] int exclusiveZone() const;
    void setExclusiveZone(int zone);
    [[nodiscard]] ExclusionMode::Enum exclusionMode() const;
    void setExclusionMode(ExclusionMode::Enum mode);
    [[nodiscard]] Region* mask() const;
    void setMask(Region* mask);
    [[nodiscard]] WlrLayer::Enum layer() const;
    void setLayer(WlrLayer::Enum value);
    [[nodiscard]] WlrKeyboardFocus::Enum keyboardFocus() const;
    void setKeyboardFocus(WlrKeyboardFocus::Enum value);
    [[nodiscard]] bool aboveWindows() const;
    void setAboveWindows(bool value);
    [[nodiscard]] bool focusable() const;
    void setFocusable(bool value);
    [[nodiscard]] bool clickThrough() const;

    // To the front of the always-on-top windows, without taking the focus: for
    // a pop-up that must show over a fullscreen app that pins itself there.
    Q_INVOKABLE void stackOnTop();
    // The same, but only when a window covering the screen has got over it.
    Q_INVOKABLE void stayOnTop();

    // Re-anchors to the current screen's geometry.
    void updateGeometry();
    [[nodiscard]] QRect layoutArea(QScreen* screen) const;
    // True when `windowPoint` (content coordinates) is interactive.
    [[nodiscard]] bool hitTest(const QPointF& windowPoint) const;

signals:
    void nameChanged();
    void exclusiveZoneChanged();
    void exclusionModeChanged();
    void maskChanged();
    void layerChanged();
    void keyboardFocusChanged();
    void aboveWindowsChanged();
    void focusableChanged();
    void clickThroughChanged();

protected:
    void componentComplete() override;
    void applyImplicitSize() override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private slots:
    void poll();

private:
    void updateClickThrough();
    void applyWindowStyles();
    void placeOnDesktop();
    void keepOnDesktop(bool now = false); // the widgets' window
    void releaseAppBar();
    // Registers/updates the appbar so the work area excludes this window.
    void updateAppBar();
    // Whether this window has the keyboard, or may be given it.
    [[nodiscard]] bool holdsKeyboard() const;

    PanelWindowAnchors* const m_anchors;
    PanelWindowMargins* const m_margins;
    QString m_name;
    int m_exclusiveZone = -1;
    ExclusionMode::Enum m_exclusionMode = ExclusionMode::Auto;
    Region* m_mask = nullptr;
    WlrLayer::Enum m_layer = WlrLayer::Top;
    WlrKeyboardFocus::Enum m_keyboardFocus = WlrKeyboardFocus::None;
    bool m_aboveWindows = true;
    bool m_clickThrough = false;
    bool m_holdsKeyboard = false; // as of the last updateGeometry()
    int m_sinceOrdered = 0; // polls since keepOnDesktop() looked
    int m_appBarEdge = -1; // ABE_* edge, -1 for none
    quintptr m_appBarWindow = 0; // HWND while an appbar is registered
    QRect m_lastScreenGeometry;
    QTimer m_pollTimer;
};

// Upstream's plain (non-layer) window, used by settings and dialogs.
class FloatingWindow : public QsWindow {
    Q_OBJECT
    QML_NAMED_ELEMENT(FloatingWindow)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    // Takes a tile like any app, where a dialog stays floating over them.
    Q_PROPERTY(bool tiled MEMBER m_tiled)

public:
    explicit FloatingWindow(QWindow* parent = nullptr);

    [[nodiscard]] QString name() const;
    void setName(const QString& name);

signals:
    void nameChanged();

protected:
    void showEvent(QShowEvent* event) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    QString m_name;
    bool m_tiled = false;
};

} // namespace qs::shim
