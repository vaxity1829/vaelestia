#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

#include <functional>

class QGuiApplication;

namespace app {

// The installer and uninstaller behind shims/qs/modules/setup. The installer
// runs from the folder the setup program unpacked (src/setup/stub.cpp) and
// copies that folder into place; the uninstaller runs from the installed one.
class Setup : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool uninstalling READ uninstalling CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString installedVersion READ installedVersion CONSTANT)
    // What is installed is newer than this.
    Q_PROPERTY(bool downgrading READ downgrading CONSTANT)
    // Where it is installed now; empty when it is not.
    Q_PROPERTY(QString installedFolder READ installedFolder CONSTANT)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QString folderProblem READ folderProblem NOTIFY folderChanged)
    Q_PROPERTY(bool shellRunning READ shellRunning CONSTANT)
    // What the switches begin as: an update keeps what is there.
    Q_PROPERTY(QVariantMap defaults READ defaults CONSTANT)
    // "Everyone on this PC": needs the setup file, to run it as administrator.
    Q_PROPERTY(bool canInstallForAll READ canInstallForAll CONSTANT)
    Q_PROPERTY(bool installedForAll READ installedForAll CONSTANT)
    Q_PROPERTY(QString allUsersFolder READ allUsersFolder CONSTANT)
    Q_PROPERTY(int requiredMB READ requiredMB CONSTANT)
    Q_PROPERTY(QVariantMap colours READ colours CONSTANT)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString step READ step NOTIFY progressChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    enum State {
        Ready,
        Working,
        Done,
        Failed
    };
    Q_ENUM(State)

    explicit Setup(bool uninstalling, QObject* parent = nullptr);

    [[nodiscard]] bool uninstalling() const { return m_uninstalling; }
    [[nodiscard]] QString version() const;
    [[nodiscard]] QString installedVersion() const { return m_installedVersion; }
    [[nodiscard]] bool downgrading() const;
    [[nodiscard]] QString installedFolder() const { return m_installedFolder; }
    [[nodiscard]] QString folder() const { return m_folder; }
    void setFolder(const QString& folder);
    [[nodiscard]] QString folderProblem() const;
    [[nodiscard]] bool shellRunning() const { return m_shellRunning; }
    [[nodiscard]] QVariantMap defaults() const { return m_defaults; }
    [[nodiscard]] bool canInstallForAll() const { return !m_setupFile.isEmpty(); }
    [[nodiscard]] bool installedForAll() const { return m_installedForAll; }
    [[nodiscard]] QString allUsersFolder() const;
    [[nodiscard]] int requiredMB() const { return m_requiredMB; }
    [[nodiscard]] QVariantMap colours() const;
    [[nodiscard]] State state() const { return m_state; }
    [[nodiscard]] QString step() const { return m_step; }
    [[nodiscard]] double progress() const { return m_progress; }
    [[nodiscard]] QString error() const { return m_error; }

    // Room left on the drive a folder would be on, in words.
    Q_INVOKABLE [[nodiscard]] QString freeSpace(const QString& folder) const;
    // Windows' own folder picker.
    Q_INVOKABLE void chooseFolder();

    // Options: scope ("me" or "all"), startMenu, desktop, autostart, and the
    // shell's own switches (see kChoices in setup.cpp).
    Q_INVOKABLE void install(const QVariantMap& options);
    // Options: settings (delete those too).
    Q_INVOKABLE void uninstall(const QVariantMap& options);
    // Starts the installed shell.
    Q_INVOKABLE void launch();
    // Ends the program.
    Q_INVOKABLE void finish();

    // After an uninstall, has the installed files removed once we have left.
    void removeFiles();

signals:
    void folderChanged();
    void stateChanged();
    void progressChanged();

private:
    bool preview();
    QString doInstall(const QString& folder, const QVariantMap& options);
    QString doInstallForAll(const QVariantMap& options);
    QString doUninstall(const QString& folder);
    void report(const QString& step, double progress);
    void run(std::function<QString()> work);

    bool m_uninstalling;
    bool m_shellRunning = false;
    bool m_installedForAll = false;
    bool m_removeSettings = false;
    bool m_uninstalled = false; // and so the files are still to go
    int m_requiredMB = 0;
    State m_state = Ready;
    QVariantMap m_defaults;
    QString m_setupFile;
    QString m_folder;
    QString m_installedVersion;
    QString m_installedFolder;
    QString m_removedFolder; // whose files are to go after we have left
    QString m_step;
    QString m_error;
    double m_progress = 0;
};

// `vaelestia-shell --setup` and `--uninstall` come here instead of the shell.
int runSetup(QGuiApplication& app, bool uninstalling);

} // namespace app
