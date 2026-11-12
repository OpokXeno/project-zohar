#include "zohar/za_dev.h"

#include "zohar/zlog.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

struct ZaDevice {
    ZaBank *bank = nullptr;
    SDL_AudioStream *stream = nullptr; /* null for a stepped device */
    std::atomic<uint64_t> frames_given{0};
    std::atomic<float> volume{1.0f};
    std::vector<int16_t> buffer;
    /* Stepped devices only. */
    uint64_t opened_at_ns = 0;  /* the program time when the device opened */
    uint64_t frames_due = 0;    /* the frames that the program time has called for so far */
    bool paused = false;
    std::FILE *wav = nullptr;
    uint64_t wav_frames = 0;
};

namespace {

/* The stepped output's settings and its open devices. */
struct Stepped {
    std::mutex mutex;
    bool enabled = false;
    std::FILE *wav = nullptr; /* handed to the first device that opens */
    uint64_t time_ns = 0;
    std::vector<ZaDevice *> devices;
} g_stepped;

/* The speed of the system outputs (za_dev_set_rate) and the devices it applies to. */
struct Rate {
    std::mutex mutex;
    double ratio = 1.0;
    bool paused = false; /* za_dev_pause_outputs */
    std::vector<ZaDevice *> devices;
} g_rate;

/* za_dev_set_silent: the outputs open on the platform library's null device. */
std::atomic<bool> g_silent{false};

/* za_dev_output_counters */
struct OutputCounters {
    std::atomic<uint64_t> requests{0}, late_requests{0}, late_us{0};
} g_output;

void put_u32(uint8_t *out, uint32_t v) {
    for (int i = 0; i < 4; i++)
        out[i] = static_cast<uint8_t>(v >> (8 * i));
}

/* The header of a 16-bit stereo WAV file holding the given number of frames. */
void write_wav_header(std::FILE *f, uint64_t frames) {
    uint64_t bytes64 = frames * 4;
    uint32_t bytes = bytes64 > 0xffffffffull - 36 ? 0xffffffffu - 36 : static_cast<uint32_t>(bytes64);
    uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0};
    put_u32(h + 4, 36 + bytes);
    put_u32(h + 24, ZA_DEV_SAMPLE_RATE);
    put_u32(h + 28, ZA_DEV_SAMPLE_RATE * 4);
    h[32] = 4;
    h[34] = 16;
    std::memcpy(h + 36, "data", 4);
    put_u32(h + 40, bytes);
    std::fseek(f, 0, SEEK_SET);
    std::fwrite(h, 1, sizeof(h), f);
    std::fseek(f, 0, SEEK_END);
}

void apply_volume(ZaDevice *d, int frames) {
    float volume = d->volume.load(std::memory_order_relaxed);
    if (volume < 0.999f) {
        for (int i = 0; i < frames * 2; i++)
            d->buffer[static_cast<size_t>(i)] =
                static_cast<int16_t>(static_cast<float>(d->buffer[static_cast<size_t>(i)]) * volume);
    }
}

/* The system asks for more sound: render it from the bank on this thread. */
void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional_amount, int) {
    ZaDevice *d = static_cast<ZaDevice *>(user);
    int frames = additional_amount / 4;
    if (frames <= 0)
        return;
    const uint64_t start = SDL_GetTicksNS();
    if (d->buffer.size() < static_cast<size_t>(frames) * 2)
        d->buffer.resize(static_cast<size_t>(frames) * 2);
    za_bank_render(d->bank, d->buffer.data(), frames);
    apply_volume(d, frames);
    SDL_PutAudioStreamData(stream, d->buffer.data(), frames * 4);
    d->frames_given.fetch_add(static_cast<uint64_t>(frames));
    /* Mixing slower than the sound plays leaves the output without sound for the difference. */
    const uint64_t took = SDL_GetTicksNS() - start;
    const uint64_t lasts = static_cast<uint64_t>(frames) * 1000000000ull / ZA_DEV_SAMPLE_RATE;
    g_output.requests.fetch_add(1, std::memory_order_relaxed);
    if (took > lasts) {
        g_output.late_requests.fetch_add(1, std::memory_order_relaxed);
        g_output.late_us.fetch_add((took - lasts) / 1000, std::memory_order_relaxed);
    }
}

} // namespace

ZaDevice *za_dev_open(ZaBank *bank) {
    {
        std::lock_guard<std::mutex> lock(g_stepped.mutex);
        if (g_stepped.enabled) {
            ZaDevice *d = new ZaDevice();
            d->bank = bank;
            d->opened_at_ns = g_stepped.time_ns;
            d->wav = g_stepped.wav;
            g_stepped.wav = nullptr;
            g_stepped.devices.push_back(d);
            return d;
        }
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO)) {
        /* The null output is chosen above the environment, so that a hidden run never reaches
         * the speakers. It takes the sound at the rate of a real device. */
        if (g_silent.load())
            SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        zlog_write(zlog_channel("audio"), ZLOG_WARN, "no audio system: %s", SDL_GetError());
        return nullptr;
    }
    ZaDevice *d = new ZaDevice();
    d->bank = bank;
    SDL_AudioSpec spec;
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq = ZA_DEV_SAMPLE_RATE;
    d->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, d);
    if (!d->stream) {
        zlog_write(zlog_channel("audio"), ZLOG_WARN, "no audio output: %s", SDL_GetError());
        delete d;
        return nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(g_rate.mutex);
        if (g_rate.ratio != 1.0)
            SDL_SetAudioStreamFrequencyRatio(d->stream, static_cast<float>(g_rate.ratio));
        g_rate.devices.push_back(d);
        if (g_rate.paused)
            return d;
    }
    SDL_ResumeAudioStreamDevice(d->stream);
    return d;
}

void za_dev_output_counters(ZaDevOutputCounters *out) {
    if (!out)
        return;
    out->requests = g_output.requests.load(std::memory_order_relaxed);
    out->late_requests = g_output.late_requests.load(std::memory_order_relaxed);
    out->late_us = g_output.late_us.load(std::memory_order_relaxed);
}

void za_dev_set_silent(bool silent) {
    g_silent.store(silent);
}

void za_dev_pause_outputs(bool paused) {
    std::lock_guard<std::mutex> lock(g_rate.mutex);
    if (g_rate.paused == paused)
        return;
    g_rate.paused = paused;
    for (ZaDevice *d : g_rate.devices) {
        if (paused)
            SDL_PauseAudioStreamDevice(d->stream);
        else
            SDL_ResumeAudioStreamDevice(d->stream);
    }
}

void za_dev_set_rate(double ratio) {
    ratio = std::clamp(ratio, 0.5, 2.0);
    std::lock_guard<std::mutex> lock(g_rate.mutex);
    g_rate.ratio = ratio;
    for (ZaDevice *d : g_rate.devices)
        SDL_SetAudioStreamFrequencyRatio(d->stream, static_cast<float>(ratio));
}

void za_dev_close(ZaDevice *d) {
    if (!d)
        return;
    if (!d->stream) {
        std::lock_guard<std::mutex> lock(g_stepped.mutex);
        auto &list = g_stepped.devices;
        list.erase(std::remove(list.begin(), list.end(), d), list.end());
        if (d->wav)
            std::fclose(d->wav);
        delete d;
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_rate.mutex);
        auto &list = g_rate.devices;
        list.erase(std::remove(list.begin(), list.end(), d), list.end());
    }
    SDL_DestroyAudioStream(d->stream);
    delete d;
}

void za_dev_pause(ZaDevice *d, bool paused) {
    if (!d->stream) {
        std::lock_guard<std::mutex> lock(g_stepped.mutex);
        d->paused = paused;
        return;
    }
    if (paused)
        SDL_PauseAudioStreamDevice(d->stream);
    else
        SDL_ResumeAudioStreamDevice(d->stream);
}

void za_dev_set_volume(ZaDevice *d, float volume) {
    d->volume.store(volume < 0.0f ? 0.0f : volume > 1.0f ? 1.0f : volume);
}

uint64_t za_dev_played_ns(ZaDevice *d) {
    if (!d->stream)
        return d->frames_given.load() * 1000000000ull / ZA_DEV_SAMPLE_RATE;
    uint64_t given = d->frames_given.load();
    int queued_bytes = SDL_GetAudioStreamQueued(d->stream);
    uint64_t queued = queued_bytes > 0 ? static_cast<uint64_t>(queued_bytes) / 4 : 0;
    uint64_t played = given > queued ? given - queued : 0;
    return played * 1000000000ull / ZA_DEV_SAMPLE_RATE;
}

uint64_t za_dev_clock_source(void *user) {
    return za_dev_played_ns(static_cast<ZaDevice *>(user));
}

int za_dev_set_stepped(bool stepped, const char *wav_path) {
    std::lock_guard<std::mutex> lock(g_stepped.mutex);
    g_stepped.enabled = stepped;
    if (g_stepped.wav) {
        std::fclose(g_stepped.wav);
        g_stepped.wav = nullptr;
    }
    if (stepped && wav_path && *wav_path) {
        g_stepped.wav = std::fopen(wav_path, "wb");
        if (!g_stepped.wav)
            return Z_ERROR_IO;
        write_wav_header(g_stepped.wav, 0);
    }
    return Z_OK;
}

void za_dev_step_to(uint64_t time_ns) {
    std::lock_guard<std::mutex> lock(g_stepped.mutex);
    if (time_ns > g_stepped.time_ns)
        g_stepped.time_ns = time_ns;
    for (ZaDevice *d : g_stepped.devices) {
        uint64_t elapsed = g_stepped.time_ns - d->opened_at_ns;
        /* Seconds and the remainder apart, so the product cannot overflow. */
        uint64_t due =
            elapsed / 1000000000ull * ZA_DEV_SAMPLE_RATE + elapsed % 1000000000ull * ZA_DEV_SAMPLE_RATE / 1000000000ull;
        if (due <= d->frames_due)
            continue;
        uint64_t count = due - d->frames_due;
        d->frames_due = due;
        if (d->paused)
            continue;
        while (count > 0) {
            int frames = count > 4096 ? 4096 : static_cast<int>(count);
            if (d->buffer.size() < static_cast<size_t>(frames) * 2)
                d->buffer.resize(static_cast<size_t>(frames) * 2);
            za_bank_render(d->bank, d->buffer.data(), frames);
            apply_volume(d, frames);
            if (d->wav) {
                std::fwrite(d->buffer.data(), 4, static_cast<size_t>(frames), d->wav);
                d->wav_frames += static_cast<uint64_t>(frames);
            }
            d->frames_given.fetch_add(static_cast<uint64_t>(frames));
            count -= static_cast<uint64_t>(frames);
        }
        /* The sizes in the header are kept current: the process may end without closing the device. */
        if (d->wav) {
            write_wav_header(d->wav, d->wav_frames);
            std::fflush(d->wav);
        }
    }
}
