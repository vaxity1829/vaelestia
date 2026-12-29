#pragma once

// Quickshell's DesktopEntries on Windows: one entry per application in the
// shell's AppsFolder, which is what the Start menu lists.

#include <qimage.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qstringlist.h>

#include "objectmodel.hpp"

namespace qs::shim {

// The icon an entry names ("shellapp:..."), or a null image for other names.
QImage shellAppIcon(const QString& name, int size);

class DesktopEntry : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DesktopEntry)
    QML_UNCREATABLE("DesktopEntry instances are provided by DesktopEntries")

    // These notify rather than being CONSTANT: AppDb forwards the change signals.
    Q_PROPERTY(QString id MEMBER m_id NOTIFY changed)
    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QString genericName MEMBER m_genericName NOTIFY changed)
    Q_PROPERTY(QString comment MEMBER m_comment NOTIFY changed)
    Q_PROPERTY(QString icon MEMBER m_icon NOTIFY changed)
    Q_PROPERTY(QString execString MEMBER m_execString NOTIFY changed)
    Q_PROPERTY(QString startupClass MEMBER m_startupClass NOTIFY changed)
    Q_PROPERTY(QString workingDirectory MEMBER m_workingDirectory NOTIFY changed)
    Q_PROPERTY(QStringList command MEMBER m_command NOTIFY changed)
    Q_PROPERTY(QStringList categories MEMBER m_categories NOTIFY changed)
    Q_PROPERTY(QStringList keywords MEMBER m_keywords NOTIFY changed)
    Q_PROPERTY(bool runInTerminal MEMBER m_runInTerminal NOTIFY changed)
    Q_PROPERTY(bool noDisplay MEMBER m_noDisplay NOTIFY changed)

public:
    DesktopEntry(const QString& id, const QString& name, const QString& target, QObject* parent = nullptr);

    Q_INVOKABLE void execute() const;

    [[nodiscard]] bool matches(const QString& needle) const;

signals:
    void changed();

private:
    QString m_id;
    QString m_name;
    QString m_genericName;
    QString m_comment;
    QString m_icon;
    QString m_execString;
    QString m_startupClass;
    QString m_workingDirectory;
    QStringList m_command;
    QStringList m_categories;
    QStringList m_keywords;
    bool m_runInTerminal = false;
    bool m_noDisplay = false;
};

class DesktopEntries : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DesktopEntries)
    QML_SINGLETON

    Q_PROPERTY(qs::shim::ObjectModel* applications READ applications CONSTANT)

public:
    explicit DesktopEntries(QObject* parent = nullptr);

    [[nodiscard]] ObjectModel* applications() const;

    Q_INVOKABLE qs::shim::DesktopEntry* byId(const QString& id) const;
    Q_INVOKABLE qs::shim::DesktopEntry* heuristicLookup(const QString& name) const;

private:
    void scan();

    ObjectModel* const m_applications;
    QList<DesktopEntry*> m_entries;
};

} // namespace qs::shim
