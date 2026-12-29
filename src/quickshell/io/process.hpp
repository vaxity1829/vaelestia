#pragma once

// Quickshell.Io Process and its stream parsers. As in Quickshell, nothing runs
// until `running` becomes true (or exec() is called).

#include <qobject.h>
#include <qprocess.h>
#include <qqmlintegration.h>
#include <qqmlparserstatus.h>
#include <qvariant.h>

namespace qs::io {

class DataStreamParser : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DataStreamParser)
    QML_UNCREATABLE("DataStreamParser is abstract")

public:
    using QObject::QObject;

    virtual void begin() {}

    virtual void append(const QByteArray& data) = 0;

    virtual void end() {}

signals:
    void read(const QString& data);
};

// Collects the whole stream into `text`
class StdioCollector : public DataStreamParser {
    Q_OBJECT
    QML_NAMED_ELEMENT(StdioCollector)

    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool waitForEnd MEMBER m_waitForEnd NOTIFY waitForEndChanged)

public:
    using DataStreamParser::DataStreamParser;

    [[nodiscard]] QString text() const { return m_text; }

    void begin() override;
    void append(const QByteArray& data) override;
    void end() override;

signals:
    void textChanged();
    void waitForEndChanged();
    void streamFinished();

private:
    QByteArray m_data;
    QString m_text;
    bool m_waitForEnd = true;
};

// Emits read() once per chunk separated by `splitMarker`
class SplitParser : public DataStreamParser {
    Q_OBJECT
    QML_NAMED_ELEMENT(SplitParser)

    Q_PROPERTY(QString splitMarker MEMBER m_splitMarker NOTIFY splitMarkerChanged)

public:
    using DataStreamParser::DataStreamParser;

    void begin() override { m_buffer.clear(); }

    void append(const QByteArray& data) override;
    void end() override;

signals:
    void splitMarkerChanged();

private:
    void emitChunk(const QByteArray& chunk);

    QString m_splitMarker = QStringLiteral("\n");
    QByteArray m_buffer;
};

class Process : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Process)

    Q_PROPERTY(QStringList command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(QString workingDirectory MEMBER m_workingDirectory NOTIFY configChanged)
    Q_PROPERTY(QVariantMap environment MEMBER m_environment NOTIFY configChanged)
    Q_PROPERTY(bool clearEnvironment MEMBER m_clearEnvironment NOTIFY configChanged)
    Q_PROPERTY(bool stdinEnabled MEMBER m_stdinEnabled NOTIFY configChanged)
    Q_PROPERTY(int processId READ processId NOTIFY runningChanged)
// `stdout`/`stderr` are macros in <stdio.h> (pulled in via qprocess.h); undefine
// them across the property declarations so moc sees the raw names.
#pragma push_macro("stdout")
#pragma push_macro("stderr")
#undef stdout
#undef stderr
    Q_PROPERTY(qs::io::DataStreamParser* stdout MEMBER m_stdoutParser NOTIFY configChanged)
    Q_PROPERTY(qs::io::DataStreamParser* stderr MEMBER m_stderrParser NOTIFY configChanged)
#pragma pop_macro("stdout")
#pragma pop_macro("stderr")

public:
    explicit Process(QObject* parent = nullptr);
    ~Process() override;

    [[nodiscard]] QStringList command() const { return m_command; }

    void setCommand(const QStringList& command);

    [[nodiscard]] bool running() const;
    void setRunning(bool running);
    [[nodiscard]] int processId() const;

    void classBegin() override {}

    void componentComplete() override;

    // exec([...]) or exec({ command, workingDirectory, environment })
    Q_INVOKABLE void exec(const QVariant& context);
    Q_INVOKABLE void write(const QString& data);
    Q_INVOKABLE void signal(int signal);
    Q_INVOKABLE void startDetached();

signals:
    void commandChanged();
    void runningChanged();
    void configChanged();
    void started();
    void exited(int exitCode, int exitStatus);

private:
    void launch();
    void stopProcess();
    void prepare(QProcess* process) const;

    QStringList m_command;
    QString m_workingDirectory;
    QVariantMap m_environment;
    DataStreamParser* m_stdoutParser = nullptr;
    DataStreamParser* m_stderrParser = nullptr;
    QProcess* m_process = nullptr;
    bool m_clearEnvironment = false;
    bool m_stdinEnabled = false;
    bool m_wantsRunning = false;
    bool m_complete = false;
};

} // namespace qs::io
