#include "pipewire.hpp"

#include <qcoreapplication.h>
#include <qdebug.h>
#include <qloggingcategory.h>
#include <qqmlengine.h>
#include <qtimer.h>

#include <algorithm>

#include <windows.h>

#include <initguid.h> // emits the PKEY_* definitions in this translation unit

#include <audioclient.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>

#include <functiondiscoverykeys_devpkey.h> // needs DEFINE_PROPERTYKEY from above
#include <tlhelp32.h>

Q_LOGGING_CATEGORY(lcAudioShim, "caelestia.audio.shim")

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;

namespace {

QString deviceId(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (device && SUCCEEDED(device->GetId(&id))) {
        QString result = QString::fromWCharArray(id);
        CoTaskMemFree(id);
        return result;
    }
    return {};
}

// Setting the default device has no documented interface; this is the one the
// Sound control panel and audio switchers use. Only the last-but-one method is
// called, the others hold its place in the table.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE unused1() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused2() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused3() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused4() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused5() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused6() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused7() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused8() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused9() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused10() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR device, ERole role) = 0;
};

// `id` is a device's key in the node map; application streams are not devices.
bool setWindowsDefault(const QString& id) {
    if (id.isEmpty() || id.startsWith(u"stream-"_s))
        return false;
    const CLSID client{ 0x870af99c, 0x171d, 0x4f9e, { 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9 } };
    IPolicyConfig* policy = nullptr;
    if (FAILED(CoCreateInstance(client, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), reinterpret_cast<void**>(&policy))))
        return false;
    bool done = true;
    for (const ERole role : { eConsole, eMultimedia, eCommunications })
        done = SUCCEEDED(policy->SetDefaultEndpoint(reinterpret_cast<PCWSTR>(id.utf16()), role)) && done;
    policy->Release();
    return done;
}

} // namespace

// ── PwNodeAudio ──────────────────────────────────────────────────────────────

PwNodeAudio::PwNodeAudio(QObject* parent)
    : QObject(parent) {}

PwNodeAudio::~PwNodeAudio() {
    if (m_endpoint)
        m_endpoint->Release();
    if (m_sessionVolume)
        static_cast<ISimpleAudioVolume*>(m_sessionVolume)->Release();
}

bool PwNodeAudio::muted() const {
    return m_muted;
}

void PwNodeAudio::setMuted(bool muted) {
    if (m_endpoint)
        m_endpoint->SetMute(muted, nullptr);
    else if (m_sessionVolume) {
        auto* session = static_cast<ISimpleAudioVolume*>(m_sessionVolume);
        BOOL current = muted;
        if (session && SUCCEEDED(session->GetMute(&current)) && current != muted)
            session->SetMute(muted, nullptr);
    }
    if (m_muted != muted) {
        m_muted = muted;
        emit mutedChanged();
    }
}

float PwNodeAudio::volume() const {
    return m_volume;
}

void PwNodeAudio::setVolume(float volume) {
    volume = std::clamp(volume, 0.0f, 1.0f);
    if (m_endpoint)
        m_endpoint->SetMasterVolumeLevelScalar(volume, nullptr);
    else if (m_sessionVolume) {
        auto* session = static_cast<ISimpleAudioVolume*>(m_sessionVolume);
        float current = 0.0f;
        if (session && SUCCEEDED(session->GetMasterVolume(&current)) && qAbs(current - volume) > 0.001f)
            session->SetMasterVolume(volume, nullptr);
    }
    if (qAbs(m_volume - volume) > 0.001f) {
        m_volume = volume;
        emit volumeChanged();
    }
}

// Both setters take ownership of one COM reference.
void PwNodeAudio::setEndpoint(IAudioEndpointVolume* endpoint) {
    if (m_endpoint)
        m_endpoint->Release();
    m_endpoint = endpoint;
    refresh();
}

void PwNodeAudio::setSessionVolume(void* simpleVolume) {
    if (m_sessionVolume)
        static_cast<ISimpleAudioVolume*>(m_sessionVolume)->Release();
    m_sessionVolume = simpleVolume;
    refresh();
}

void PwNodeAudio::refresh() {
    BOOL muted = FALSE;
    float volume = 0.0f;
    if (m_endpoint) {
        m_endpoint->GetMute(&muted);
        m_endpoint->GetMasterVolumeLevelScalar(&volume);
    } else if (m_sessionVolume) {
        auto* session = static_cast<ISimpleAudioVolume*>(m_sessionVolume);
        session->GetMute(&muted);
        session->GetMasterVolume(&volume);
    }
    if (m_muted != (muted != FALSE)) {
        m_muted = muted != FALSE;
        emit mutedChanged();
    }
    if (qAbs(m_volume - volume) > 0.001f) {
        m_volume = volume;
        emit volumeChanged();
    }
}

// ── PwNode ───────────────────────────────────────────────────────────────────

PwNode::PwNode(Kind kind, QString id, QObject* parent)
    : QObject(parent)
    , m_kind(kind)
    , m_id(std::move(id))
    , m_audio(new PwNodeAudio(this)) {}

PwNode::~PwNode() = default;

QString PwNode::name() const {
    return m_name;
}

QString PwNode::description() const {
    return m_description;
}

QString PwNode::nick() const {
    return m_name;
}

QVariantMap PwNode::properties() const {
    QVariantMap map;
    map.insert(u"application.name"_s, m_name);
    map.insert(u"node.description"_s, m_description);
    return map;
}

bool PwNode::isStream() const {
    return m_kind == Stream;
}

bool PwNode::isSink() const {
    return m_kind == Sink;
}

bool PwNode::isSource() const {
    return m_kind == Source;
}

bool PwNode::ready() const {
    return m_ready;
}

PwNodeAudio* PwNode::audio() const {
    return m_audio;
}

QString PwNode::nodeId() const {
    return m_id;
}

void PwNode::setEndpointDevice(IMMDeviceEnumerator* enumerator, const QString& deviceId) {
    if (m_ready && m_deviceId == deviceId) {
        m_audio->refresh(); // picks up volume changes made outside the shell
        return;
    }
    m_deviceId = deviceId;
    IMMDevice* device = nullptr;
    if (!enumerator || FAILED(enumerator->GetDevice(reinterpret_cast<const wchar_t*>(deviceId.utf16()), &device)) || !device)
        return;

    IAudioEndpointVolume* endpointVolume = nullptr;
    if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                  reinterpret_cast<void**>(&endpointVolume)))) {
        m_audio->setEndpoint(endpointVolume);
        if (!m_ready) {
            m_ready = true;
            emit readyChanged();
        }
    }

    // Friendly names come from the device property store.
    IPropertyStore* store = nullptr;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && store) {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value))) {
            m_description = QString::fromWCharArray(value.pwszVal);
            PropVariantClear(&value);
        }
        if (SUCCEEDED(store->GetValue(PKEY_Device_DeviceDesc, &value))) {
            m_name = QString::fromWCharArray(value.pwszVal);
            PropVariantClear(&value);
        }
        store->Release();
    }
    if (m_description.isEmpty())
        m_description = m_name;
    device->Release();
}

void PwNode::setStreamSession(IAudioSessionManager2* manager, void* session) {
    Q_UNUSED(manager);
    auto* control = static_cast<IAudioSessionControl2*>(session);
    if (!control)
        return;
    if (m_ready) {
        m_audio->refresh();
        return;
    }
    ISimpleAudioVolume* simple = nullptr;
    if (SUCCEEDED(control->QueryInterface(__uuidof(ISimpleAudioVolume), reinterpret_cast<void**>(&simple)))) {
        m_audio->setSessionVolume(simple);
        LPWSTR displayName = nullptr;
        if (SUCCEEDED(control->GetDisplayName(&displayName)) && displayName) {
            m_description = QString::fromWCharArray(displayName);
            CoTaskMemFree(displayName);
        }
        DWORD pid = 0;
        if (SUCCEEDED(control->GetProcessId(&pid)) && pid) {
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot != INVALID_HANDLE_VALUE) {
                PROCESSENTRY32W entry{};
                entry.dwSize = sizeof(entry);
                if (Process32FirstW(snapshot, &entry)) {
                    do {
                        if (entry.th32ProcessID == pid) {
                            m_name = QString::fromWCharArray(entry.szExeFile);
                            break;
                        }
                    } while (Process32NextW(snapshot, &entry));
                }
                CloseHandle(snapshot);
            }
        }
        if (!m_ready) {
            m_ready = true;
            emit readyChanged();
        }
    }
}

// ── PwObjectTracker ──────────────────────────────────────────────────────────

PwObjectTracker::PwObjectTracker(QObject* parent)
    : QObject(parent) {}

QVariantList PwObjectTracker::objects() const {
    return m_objects;
}

void PwObjectTracker::setObjects(const QVariantList& objects) {
    // Quickshell's tracker keeps node property caches alive; volume/mute state
    // is read directly from the audio controls here, so tracking is a no-op.
    m_objects = objects;
    emit objectsChanged();
}

// ── Pipewire ─────────────────────────────────────────────────────────────────

Pipewire::Pipewire(QObject* parent)
    : QObject(parent)
    , m_nodes(new qs::shim::ObjectModel(this)) {
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                  reinterpret_cast<void**>(&m_enumerator))))
        qCWarning(lcAudioShim) << "MMDeviceEnumerator unavailable; audio devices will be missing";

    auto* timer = new QTimer(this);
    timer->setInterval(2000);
    connect(timer, &QTimer::timeout, this, &Pipewire::refresh);
    refresh();
    timer->start();

    // Devices come and go rarely; the level of the ones in use changes under
    // the volume keys and has to reach the pop-up at once.
    auto* levels = new QTimer(this);
    levels->setInterval(60);
    connect(levels, &QTimer::timeout, this, [this] {
        for (PwNode* node : { m_defaultSink, m_defaultSource }) {
            if (node)
                node->audio()->refresh();
        }
    });
    levels->start();
}

Pipewire::~Pipewire() {
    if (m_enumerator)
        m_enumerator->Release();
}

Pipewire* Pipewire::create(QQmlEngine* engine, QJSEngine* jsEngine) {
    Q_UNUSED(jsEngine);
    auto* instance = new Pipewire(engine);
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    return instance;
}

qs::shim::ObjectModel* Pipewire::nodes() const {
    return m_nodes;
}

PwNode* Pipewire::defaultAudioSink() const {
    return m_preferredSink ? m_preferredSink : m_defaultSink;
}

PwNode* Pipewire::defaultAudioSource() const {
    return m_preferredSource ? m_preferredSource : m_defaultSource;
}

PwNode* Pipewire::preferredDefaultAudioSink() const {
    return m_preferredSink;
}

void Pipewire::setPreferredDefaultAudioSink(PwNode* node) {
    if (m_preferredSink == node)
        return;
    // Choosing a device changes the Windows default, so every app follows.
    if (node && setWindowsDefault(m_nodeByEndpointId.key(node))) {
        m_preferredSink = nullptr;
        m_defaultSink = node;
    } else {
        m_preferredSink = node;
    }
    emit preferredDefaultAudioSinkChanged();
    emit defaultAudioSinkChanged();
}

PwNode* Pipewire::preferredDefaultAudioSource() const {
    return m_preferredSource;
}

void Pipewire::setPreferredDefaultAudioSource(PwNode* node) {
    if (m_preferredSource == node)
        return;
    // Choosing a device changes the Windows default, so every app follows.
    if (node && setWindowsDefault(m_nodeByEndpointId.key(node))) {
        m_preferredSource = nullptr;
        m_defaultSource = node;
    } else {
        m_preferredSource = node;
    }
    emit preferredDefaultAudioSourceChanged();
    emit defaultAudioSourceChanged();
}

void Pipewire::refresh() {
    if (!m_enumerator)
        return;

    QString sinkId;
    QString sourceId;
    IMMDevice* defaultDevice = nullptr;
    if (SUCCEEDED(m_enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice)) && defaultDevice) {
        sinkId = deviceId(defaultDevice);
        defaultDevice->Release();
    }
    if (SUCCEEDED(m_enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &defaultDevice)) && defaultDevice) {
        sourceId = deviceId(defaultDevice);
        defaultDevice->Release();
    }

    QList<PwNode*> newNodes;
    auto collectEndpoints = [&](EDataFlow flow, PwNode::Kind kind) {
        IMMDeviceCollection* collection = nullptr;
        if (FAILED(m_enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection)) || !collection)
            return;
        UINT count = 0;
        collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* device = nullptr;
            if (FAILED(collection->Item(i, &device)) || !device)
                continue;
            const QString id = deviceId(device);
            device->Release();
            if (id.isEmpty())
                continue;
            auto* node = m_nodeByEndpointId.value(id, nullptr);
            if (!node) {
                node = new PwNode(kind, u"endpoint-"_s + id, this);
                m_nodeByEndpointId.insert(id, node);
            }
            node->setEndpointDevice(m_enumerator, id);
            newNodes.append(node);
        }
        collection->Release();
    };
    collectEndpoints(eRender, PwNode::Sink);
    collectEndpoints(eCapture, PwNode::Source);

    // Per-application streams: sessions of the default render device.
    if (!sinkId.isEmpty()) {
        IMMDevice* device = nullptr;
        if (SUCCEEDED(m_enumerator->GetDevice(reinterpret_cast<const wchar_t*>(sinkId.utf16()), &device)) && device) {
            IAudioSessionManager2* manager = nullptr;
            if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(&manager))) && manager) {
                IAudioSessionEnumerator* enumerator = nullptr;
                if (SUCCEEDED(manager->GetSessionEnumerator(&enumerator)) && enumerator) {
                    int count = 0;
                    enumerator->GetCount(&count);
                    for (int i = 0; i < count; ++i) {
                        IAudioSessionControl* control = nullptr;
                        if (FAILED(enumerator->GetSession(i, &control)) || !control)
                            continue;
                        IAudioSessionControl2* control2 = nullptr;
                        if (SUCCEEDED(control->QueryInterface(__uuidof(IAudioSessionControl2),
                                      reinterpret_cast<void**>(&control2))) && control2) {
                            AudioSessionState state = AudioSessionStateInactive;
                            control2->GetState(&state);
                            if (state == AudioSessionStateActive) {
                                LPWSTR sessionId = nullptr;
                                QString key;
                                if (SUCCEEDED(control2->GetSessionInstanceIdentifier(&sessionId)) && sessionId) {
                                    key = QString::fromWCharArray(sessionId);
                                    CoTaskMemFree(sessionId);
                                }
                                if (!key.isEmpty()) {
                                    auto* node = m_nodeByEndpointId.value(u"stream-"_s + key, nullptr);
                                    if (!node) {
                                        node = new PwNode(PwNode::Stream, u"stream-"_s + key, this);
                                        m_nodeByEndpointId.insert(u"stream-"_s + key, node);
                                    }
                                    node->setStreamSession(manager, control2);
                                    newNodes.append(node);
                                }
                            }
                            control2->Release();
                        }
                        control->Release();
                    }
                    enumerator->Release();
                }
                manager->Release();
            }
            device->Release();
        }
    }

    // Drop nodes whose device or stream has gone away.
    for (auto it = m_nodeByEndpointId.begin(); it != m_nodeByEndpointId.end();) {
        PwNode* node = it.value();
        if (newNodes.contains(node)) {
            ++it;
            continue;
        }
        if (m_preferredSink == node) {
            m_preferredSink = nullptr;
            emit preferredDefaultAudioSinkChanged();
        }
        if (m_preferredSource == node) {
            m_preferredSource = nullptr;
            emit preferredDefaultAudioSourceChanged();
        }
        node->deleteLater();
        it = m_nodeByEndpointId.erase(it);
    }

    QList<QObject*> objects;
    for (auto* node : std::as_const(newNodes))
        objects << node;
    m_nodes->setObjects(objects); // no-op when the list is unchanged

    PwNode* sink = m_nodeByEndpointId.value(sinkId, nullptr);
    PwNode* source = m_nodeByEndpointId.value(sourceId, nullptr);
    if (sink != m_defaultSink) {
        m_defaultSink = sink;
        emit defaultAudioSinkChanged();
    }
    if (source != m_defaultSource) {
        m_defaultSource = source;
        emit defaultAudioSourceChanged();
    }
}

} // namespace qs::services::shim
