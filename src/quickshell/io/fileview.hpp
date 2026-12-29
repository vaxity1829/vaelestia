#pragma once

// Quickshell.Io FileView

#include <qfilesystemwatcher.h>
#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qqmlparserstatus.h>

namespace qs::io {

class FileViewError : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FileViewError)
    QML_SINGLETON

public:
    enum Enum : quint8 { Success = 0, Unknown = 1, FileNotFound = 2, PermissionDenied = 3, NotAFile = 4 };
    Q_ENUM(Enum)
};

class FileView : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(FileView)

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool watchChanges READ watchChanges WRITE setWatchChanges NOTIFY watchChangesChanged)
    Q_PROPERTY(bool printErrors MEMBER m_printErrors NOTIFY configChanged)

public:
    explicit FileView(QObject* parent = nullptr);

    [[nodiscard]] QString path() const { return m_path; }

    void setPath(const QString& path);

    [[nodiscard]] bool watchChanges() const { return m_watchChanges; }

    void setWatchChanges(bool watch);

    void classBegin() override {}

    void componentComplete() override;

    Q_INVOKABLE QString text();
    Q_INVOKABLE void reload();
    Q_INVOKABLE bool setText(const QString& text);

signals:
    void pathChanged();
    void watchChangesChanged();
    void configChanged();
    void textChanged();
    void loaded();
    void loadFailed(int error);
    void saved();
    void saveFailed(int error);
    void fileChanged();

private:
    [[nodiscard]] QString localPath() const;
    void scheduleLoad();
    void load();
    void watch();

    QString m_path;
    QString m_text;
    QFileSystemWatcher m_watcher;
    bool m_watchChanges = false;
    bool m_printErrors = true;
    bool m_complete = false;
    bool m_loadPending = false;
};

} // namespace qs::io
