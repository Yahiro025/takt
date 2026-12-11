#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef SW_MAX
#undef SW_MAX
#endif
#include "audio_boundary.hpp"

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <new>
#include <string_view>
#include <utility>

namespace takt {
namespace {

template <typename T>
struct ComRelease {
    void operator()(T* value) const noexcept {
        if (value) value->Release();
    }
};

template <typename T>
using ComPtr = std::unique_ptr<T, ComRelease<T>>;

std::string hresult_error(std::string_view operation, HRESULT result) {
    std::array<char, 8> digits{};
    const auto [end, error] = std::to_chars(digits.data(), digits.data() + digits.size(),
                                            static_cast<uint32_t>(result), 16);
    const std::string code = error == std::errc{} ? std::string(digits.data(), end) : "unknown";
    return std::string(operation) + " failed (HRESULT 0x" + code + ")";
}

std::string win32_error(std::string_view operation, DWORD error) {
    return std::string(operation) + " failed (Win32 error " + std::to_string(error) + ")";
}

bool retryable_device_error(HRESULT result) noexcept {
    return result == AUDCLNT_E_DEVICE_INVALIDATED ||
           result == HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
HRESULT last_error_result() noexcept {
    const DWORD error = GetLastError();
    return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
}

void drain_transport_events(KeyEventTransport* transport) noexcept {
    if (!transport) return;
    KeyEvent discarded;
    while (transport->try_pop(discarded)) {}
}


class EndpointNotification final : public IMMNotificationClient {
public:
    explicit EndpointNotification(HANDLE device_changed_event) noexcept
        : device_changed_event_(device_changed_event) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, __uuidof(IMMNotificationClient))) {
            *object = static_cast<IMMNotificationClient*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return references_.fetch_add(1, std::memory_order_relaxed) + 1;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = references_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (remaining == 0) delete this;
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) SetEvent(device_changed_event_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override {
        return S_OK;
    }

private:
    std::atomic<ULONG> references_{1};
    HANDLE device_changed_event_;
};

class EndpointRegistration {
public:
    ~EndpointRegistration() {
        if (registered_) enumerator_->UnregisterEndpointNotificationCallback(notification_.get());
    }

    HRESULT register_with(IMMDeviceEnumerator* enumerator, HANDLE device_changed_event) noexcept {
        enumerator_ = enumerator;
        auto* notification = new (std::nothrow) EndpointNotification(device_changed_event);
        if (!notification) return E_OUTOFMEMORY;
        notification_.reset(notification);
        const HRESULT result = enumerator_->RegisterEndpointNotificationCallback(notification);
        registered_ = SUCCEEDED(result);
        return result;
    }

private:
    IMMDeviceEnumerator* enumerator_ = nullptr;
    ComPtr<EndpointNotification> notification_;
    bool registered_ = false;
};

class ComApartment {
public:
    HRESULT initialize() noexcept {
        const HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        initialized_ = SUCCEEDED(result);
        return result;
    }

    ~ComApartment() {
        if (initialized_) CoUninitialize();
    }

private:
    bool initialized_ = false;
};

class MmcssRegistration {
public:
    bool start() noexcept {
        DWORD task_index = 0;
        handle_ = AvSetMmThreadCharacteristicsW(L"Audio", &task_index);
        return handle_ != nullptr;
    }

    ~MmcssRegistration() {
        if (handle_) AvRevertMmThreadCharacteristics(handle_);
    }

private:
    HANDLE handle_ = nullptr;
};

struct AudioStream {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    HANDLE event = nullptr;
    UINT32 buffer_frames = 0;

    ~AudioStream() {
        if (client) client->Stop();
        render.reset();
        client.reset();
        if (event) CloseHandle(event);
    }
};

HRESULT open_default_stream(IMMDeviceEnumerator* enumerator, AudioStream& stream) {
    IMMDevice* raw_device = nullptr;
    HRESULT result = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &raw_device);
    ComPtr<IMMDevice> device(raw_device);
    if (FAILED(result)) {
        return result;
    }

    IAudioClient* raw_client = nullptr;
    result = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                              reinterpret_cast<void**>(&raw_client));
    stream.client.reset(raw_client);
    if (FAILED(result)) {
        return result;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = kNativeChannels;
    format.nSamplesPerSec = kNativeSampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    stream.event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!stream.event) {
        return last_error_result();
    }

    // ponytail: default shared period (~10 ms); IAudioClient3 low-latency path if latency is audible
    constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    result = stream.client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr);
    if (FAILED(result)) {
        return result;
    }
    result = stream.client->SetEventHandle(stream.event);
    if (FAILED(result)) {
        return result;
    }
    result = stream.client->GetBufferSize(&stream.buffer_frames);
    if (FAILED(result)) {
        return result;
    }

    IAudioRenderClient* raw_render = nullptr;
    result = stream.client->GetService(__uuidof(IAudioRenderClient),
                                       reinterpret_cast<void**>(&raw_render));
    stream.render.reset(raw_render);
    if (FAILED(result)) {
        return result;
    }

    BYTE* silence = nullptr;
    result = stream.render->GetBuffer(stream.buffer_frames, &silence);
    if (FAILED(result)) {
        return result;
    }
    result = stream.render->ReleaseBuffer(stream.buffer_frames, AUDCLNT_BUFFERFLAGS_SILENT);
    if (FAILED(result)) {
        return result;
    }

    result = stream.client->Start();
    return result;
}

} // namespace

AudioBoundary::AudioBoundary(SoundBank samples, MixerVariation variation)
    : mixer_(std::move(samples), variation) {}

AudioBoundary::~AudioBoundary() {
    stop();
}

std::expected<void, std::string> AudioBoundary::start(KeyEventTransport& transport) {
    if (started_ || audio_thread_.joinable())
        return std::unexpected("audio boundary already started; stop it first");

    transport_ = &transport;
    startup_result_.store(E_PENDING, std::memory_order_relaxed);
    startup_signaled_ = false;
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_) {
        const std::string error = win32_error("CreateEventW", GetLastError());
        stop();
        return std::unexpected(error);
    }
    device_changed_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!device_changed_event_) {
        const std::string error = win32_error("CreateEventW", GetLastError());
        stop();
        return std::unexpected(error);
    }
    startup_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!startup_event_) {
        const std::string error = win32_error("CreateEventW", GetLastError());
        stop();
        return std::unexpected(error);
    }

    try {
        audio_thread_ = std::thread(&AudioBoundary::audio_thread_main, this);
    } catch (...) {
        stop();
        return std::unexpected("failed to create WASAPI owner thread");
    }

    const HANDLE startup_wait[] = {stop_event_, startup_event_};
    const DWORD wait_result = WaitForMultipleObjects(2, startup_wait, FALSE, INFINITE);
    if (wait_result == WAIT_OBJECT_0) {
        return std::unexpected("audio start stopped before a stream became available");
    }
    if (wait_result != WAIT_OBJECT_0 + 1) {
        const std::string error = win32_error("WaitForMultipleObjects", GetLastError());
        stop();
        return std::unexpected(error);
    }

    const HRESULT result = static_cast<HRESULT>(startup_result_.load(std::memory_order_acquire));
    if (FAILED(result)) {
        const std::string error = hresult_error("WASAPI stream start", result);
        stop();
        return std::unexpected(error);
    }
    started_ = true;
    return {};
}

void AudioBoundary::stop() {
    if (stop_event_) SetEvent(stop_event_);
    if (audio_thread_.joinable()) audio_thread_.join();

    mixer_.reset();
    mixer_.sync_bank();
    const SoundBank* active_at_stop = mixer_.active_bank();
    std::erase_if(retired_, [&](const std::unique_ptr<const SoundBank>& bank) {
        return bank.get() != active_at_stop;
    });
    transport_ = nullptr;
    started_ = false;

    if (startup_event_) CloseHandle(startup_event_);
    if (device_changed_event_) CloseHandle(device_changed_event_);
    if (stop_event_) CloseHandle(stop_event_);
    startup_event_ = nullptr;
    device_changed_event_ = nullptr;
    stop_event_ = nullptr;
}

void AudioBoundary::swap_bank(std::unique_ptr<const SoundBank> bank) {
    const SoundBank* raw = bank.get();
    retired_.push_back(std::move(bank));
    mixer_.request_bank(raw);
    if (started_) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (mixer_.active_bank() != raw && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } else {
        mixer_.sync_bank();
    }
    if (mixer_.active_bank() == raw)
        std::erase_if(retired_, [&](const std::unique_ptr<const SoundBank>& retired) {
            return retired.get() != raw;
        });
}

void AudioBoundary::signal_startup(long result) noexcept {
    if (startup_signaled_) return;
    startup_result_.store(result, std::memory_order_release);
    startup_signaled_ = true;
    SetEvent(startup_event_);
}

void AudioBoundary::trigger_device_change_for_test() noexcept {
    if (device_changed_event_) SetEvent(static_cast<HANDLE>(device_changed_event_));
}

void AudioBoundary::audio_thread_main() noexcept {
    struct ThreadLifetime {
        std::atomic<bool>& flag;
        ~ThreadLifetime() { flag.store(false, std::memory_order_release); }
    } lifetime{thread_alive_};
    thread_alive_.store(true, std::memory_order_release);

    ComApartment apartment;
    const HRESULT apartment_result = apartment.initialize();
    if (FAILED(apartment_result)) {
        signal_startup(apartment_result);
        return;
    }

    try {
        IMMDeviceEnumerator* raw_enumerator = nullptr;
        HRESULT result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                          __uuidof(IMMDeviceEnumerator),
                                          reinterpret_cast<void**>(&raw_enumerator));
        ComPtr<IMMDeviceEnumerator> enumerator(raw_enumerator);
        if (FAILED(result)) {
            signal_startup(result);
            return;
        }

        EndpointRegistration registration;
        result = registration.register_with(enumerator.get(), device_changed_event_);
        if (FAILED(result)) {
            signal_startup(result);
            return;
        }

        MmcssRegistration mmcss;
        bool stream_started = false;
        bool retry = false;
        do {
            retry = false;
            if (WaitForSingleObject(stop_event_, 0) == WAIT_OBJECT_0) break;

            AudioStream stream;
            const long injected_open = test_open_stream_error_.load(std::memory_order_acquire);
            if (FAILED(injected_open)) {
                result = static_cast<HRESULT>(injected_open);
            } else {
                result = open_default_stream(enumerator.get(), stream);
            }
            if (SUCCEEDED(result)) {
                stream_reopen_count_.fetch_add(1, std::memory_order_relaxed);
            }
            if (FAILED(result)) {
                if (stream_started) {
                    mixer_.reset();
                    mixer_.sync_bank();
                    drain_transport_events(transport_);
                    HANDLE retry_waits[] = {stop_event_, device_changed_event_};
                    constexpr DWORD kRetryBackoffMs = 50;
                    const DWORD wait_res = WaitForMultipleObjects(2, retry_waits, FALSE, kRetryBackoffMs);
                    if (wait_res == WAIT_OBJECT_0) break;
                    mixer_.sync_bank();
                    drain_transport_events(transport_);
                    retry = true;
                    continue;
                }
                if (retryable_device_error(result)) {
                    const DWORD retry_wait = WaitForSingleObject(stop_event_, 1000);
                    if (retry_wait == WAIT_OBJECT_0) break;
                    if (retry_wait == WAIT_FAILED) {
                        if (!startup_signaled_)
                            signal_startup(last_error_result());
                        break;
                    }
                    retry = true;
                    continue;
                }
                signal_startup(result);
                break;
            }

            if (!stream_started) {
                if (!mmcss.start()) {
                    result = last_error_result();
                    signal_startup(result);
                    break;
                }
                signal_startup(S_OK);
                stream_started = true;
            }

            HANDLE waits[] = {stop_event_, device_changed_event_, stream.event};
            for (;;) {
                const DWORD wait_result = WaitForMultipleObjects(3, waits, FALSE, INFINITE);
                if (wait_result == WAIT_OBJECT_0) break;
                if (wait_result == WAIT_OBJECT_0 + 1) {
                    retry = true;
                    break;
                }
                if (wait_result == WAIT_OBJECT_0 + 2) {
                    UINT32 padding = 0;
                    const long injected_render = test_render_error_.exchange(0, std::memory_order_relaxed);
                    if (FAILED(injected_render)) {
                        result = static_cast<HRESULT>(injected_render);
                    } else {
                        result = stream.client->GetCurrentPadding(&padding);
                    }
                    if (FAILED(result) || padding > stream.buffer_frames) {
                        retry = stream_started || retryable_device_error(result);
                        break;
                    }

                    const UINT32 available = stream.buffer_frames - padding;
                    if (available == 0) {
                        process(nullptr, 0);
                        continue;
                    }

                    BYTE* output = nullptr;
                    result = stream.render->GetBuffer(available, &output);
                    if (FAILED(result)) {
                        retry = stream_started || retryable_device_error(result);
                        break;
                    }

                    process(reinterpret_cast<float*>(output), available);
                    result = stream.render->ReleaseBuffer(available, 0);
                    if (FAILED(result)) {
                        retry = stream_started || retryable_device_error(result);
                        break;
                    }
                    continue;
                }
                if (stream_started) {
                    retry = true;
                    break;
                }
                if (!startup_signaled_) signal_startup(last_error_result());
                retry = false;
                break;
            }

            if (stream_started && retry) {
                mixer_.reset();
                mixer_.sync_bank();
                drain_transport_events(transport_);
            }

            if (WaitForSingleObject(stop_event_, 0) == WAIT_OBJECT_0) break;
        } while (retry);

        if (!startup_signaled_) signal_startup(E_ABORT);
    } catch (...) {
        signal_startup(E_FAIL);
    }

}

void AudioBoundary::process(float* stereo_output, uint32_t frames) noexcept {
    KeyEvent event;
    std::size_t processed = 0;
    while (processed < kMaxEventsPerCallback && transport_->try_pop(event)) {
        switch (event.kind) {
            case KeyEventKind::Down: counters_.presses.fetch_add(1, std::memory_order_relaxed); break;
            case KeyEventKind::Up: counters_.releases.fetch_add(1, std::memory_order_relaxed); break;
            case KeyEventKind::Repeat: counters_.repeats.fetch_add(1, std::memory_order_relaxed); break;
        }
        counters_.consumed_total.fetch_add(1, std::memory_order_relaxed);
        switch (mixer_.handle_event(event)) {
            case TriggerResult::Started:
                counters_.voices_started.fetch_add(1, std::memory_order_relaxed);
                break;
            case TriggerResult::PoolFull:
                counters_.voices_dropped.fetch_add(1, std::memory_order_relaxed);
                break;
            case TriggerResult::Ignored:
                break;
        }
        ++processed;
    }
    if (processed == kMaxEventsPerCallback)
        counters_.budget_exhausted.fetch_add(1, std::memory_order_relaxed);

    for (uint32_t offset = 0; offset < frames;) {
        const uint32_t chunk = std::min(frames - offset, kMaxFramesPerCallback);
        mixer_.mix(stereo_output + offset * kNativeChannels, chunk);
        offset += chunk;
    }
}

} // namespace takt
