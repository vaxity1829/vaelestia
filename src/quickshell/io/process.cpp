#include "process.hpp"

#include <qloggingcategory.h>
#include <qset.h>

#include <windows.h>

#include "wm/handover.hpp"

namespace qs::io {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcProcess, "caelestia.process")

} // namespace

// ── Parsers ──────────────────────────────────────────────────────────────────

void StdioCollector::begin() {
    m_data.clear();
    if (!m_text.isEmpty()) {
        m_text.clear();
        emit textChanged();
    }
}

void StdioCollector::append(const QByteArray& data) {
    m_data += data;
    if (!m_waitForEnd) {
        m_text = QString::fromUtf8(m_data);
        emit textChanged();
    }
}

void StdioCollector::end() {
    const QString text = QString::fromUtf8(m_data);
    if (text != m_text) {
        m_text = text;
        emit textChanged();
    }
    emit streamFinished();
}

void SplitParser::append(const QByteArray& data) {
    const QByteArray marker = m_splitMarker.toUtf8();
    if (marker.isEmpty()) {
        emitChunk(data);
        return;
    }
    m_buffer += data;
    for (qsizetype at = m_buffer.indexOf(marker); at >= 0; at = m_buffer.indexOf(marker)) {
        const QByteArray chunk = m_buffer.left(at);
        m_buffer.remove(0, at + marker.size());
        emitChunk(chunk);
    }
}

void SplitParser::end() {
    if (!m_buffer.isEmpty()) {
        emitChunk(m_buffer);
        m_buffer.clear();
    }
}

void SplitParser::emitChunk(const QByteArray& chunk) {
    QString text = QString::fromUtf8(chunk);
    if (m_splitMarker == u"\n"_s && text.endsWith(u'\r'))
        text.chop(1); // Windows programs end lines with CRLF
    emit read(text);
}

// ── Process ──────────────────────────────────────────────────────────────────

Process::Process(QObject* parent)
    : QObject(parent) {}

Process::~Process() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

void Process::setCommand(const QStringList& command) {
    if (m_command == command)
        return;
    m_command = command;
    emit commandChanged();
}

bool Process::running() const {
    return m_process || (!m_complete && m_wantsRunning);
}

void Process::setRunning(bool running) {
    m_wantsRunning = running;
    if (!m_complete)
        return; // the other properties may not be assigned yet
    if (running)
        launch();
    else
        stopProcess();
}

int Process::processId() const {
    return m_process ? static_cast<int>(m_process->processId()) : 0;
}

void Process::componentComplete() {
    m_complete = true;
    if (m_wantsRunning)
        launch();
}

void Process::exec(const QVariant& context) {
    if (context.typeId() == QMetaType::QVariantMap) {
        const auto map = context.toMap();
        setCommand(map.value(u"command"_s).toStringList());
        m_workingDirectory = map.value(u"workingDirectory"_s, m_workingDirectory).toString();
        m_environment = map.value(u"environment"_s, m_environment).toMap();
    } else {
        setCommand(context.toStringList());
    }

    // Replace whatever is still running; its completion is no longer ours.
    if (m_process) {
        m_process->kill();
        m_process = nullptr;
    }
    m_complete = true;
    m_wantsRunning = true;
    launch();
}

void Process::write(const QString& data) {
    if (m_process && m_stdinEnabled)
        m_process->write(data.toUtf8());
}

void Process::signal(int signal) {
    Q_UNUSED(signal); // Windows has no POSIX signals; every signal ends the process
    stopProcess();
}

void Process::startDetached() {
    if (m_command.isEmpty())
        return;
    QProcess process;
    prepare(&process);
    wm::handover::launched();
    process.startDetached();
}

void Process::prepare(QProcess* process) const {
    process->setProgram(m_command.first());
    process->setArguments(m_command.mid(1));
    if (!m_workingDirectory.isEmpty())
        process->setWorkingDirectory(m_workingDirectory);

    QProcessEnvironment environment =
        m_clearEnvironment ? QProcessEnvironment() : QProcessEnvironment::systemEnvironment();
    for (auto it = m_environment.cbegin(); it != m_environment.cend(); ++it) {
        if (it.value().isValid() && !it.value().isNull())
            environment.insert(it.key(), it.value().toString());
        else
            environment.remove(it.key());
    }
    process->setProcessEnvironment(environment);

    // Console programs would otherwise flash a console window.
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW;
    });
}

void Process::launch() {
    if (m_process || m_command.isEmpty() || m_command.first().isEmpty())
        return;

    auto* process = new QProcess(this);
    prepare(process);
    m_process = process;

    if (m_stdoutParser)
        m_stdoutParser->begin();
    if (m_stderrParser)
        m_stderrParser->begin();

    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        if (m_process == process && m_stdoutParser)
            m_stdoutParser->append(process->readAllStandardOutput());
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        if (m_process == process && m_stderrParser)
            m_stderrParser->append(process->readAllStandardError());
    });
    connect(process, &QProcess::started, this, &Process::started);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        if (m_process != process)
            return;
        if (m_stdoutParser) {
            m_stdoutParser->append(process->readAllStandardOutput());
            m_stdoutParser->end();
        }
        if (m_stderrParser) {
            m_stderrParser->append(process->readAllStandardError());
            m_stderrParser->end();
        }
        m_process = nullptr;
        m_wantsRunning = false;
        emit exited(code, static_cast<int>(status));
        emit runningChanged();
    });
    // As in Quickshell, a program that cannot start only clears `running`.
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        static QSet<QString> reported;
        if (!reported.contains(process->program())) {
            reported.insert(process->program());
            qCWarning(lcProcess) << "Not available on this system:" << process->program();
        }
        process->deleteLater();
        if (m_process != process)
            return;
        m_process = nullptr;
        m_wantsRunning = false;
        emit runningChanged();
    });

    process->start();
    if (!m_stdinEnabled && m_process == process)
        process->closeWriteChannel();
    emit runningChanged();
}

void Process::stopProcess() {
    if (m_process)
        m_process->kill();
}

} // namespace qs::io
