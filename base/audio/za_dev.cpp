#include "zohar/za_dev.h"

#include "zohar/zlog.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <vector>

struct ZaDevice {
    ZaBank *bank = nullptr;
    SDL_AudioStream *stream = nullptr;
    std::atomic<uint64_t> frames_given{0};
    std::atomic<float> volume{1.0f};
    std::vector<int16_t> buffer;
};

namespace {

/* The system asks for more sound: render it from the bank on this thread. */
void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional_amount, int) {
    ZaDevice *d = static_cast<ZaDevice *>(user);
    int frames = additional_amount / 4;
    if (frames <= 0)
        return;
    if (d->buffer.size() < static_cast<size_t>(frames) * 2)
        d->buffer.resize(static_cast<size_t>(frames) * 2);
    za_bank_render(d->bank, d->buffer.data(), frames);
    float volume = d->volume.load(std::memory_order_relaxed);
    if (volume < 0.999f) {
        for (int i = 0; i < frames * 2; i++)
            d->buffer[static_cast<size_t>(i)] =
                static_cast<int16_t>(static_cast<float>(d->buffer[static_cast<size_t>(i)]) * volume);
    }
    SDL_PutAudioStreamData(stream, d->buffer.data(), frames * 4);
    d->frames_given.fetch_add(static_cast<uint64_t>(frames));
}

} // namespace

ZaDevice *za_dev_open(ZaBank *bank) {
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
    SDL_ResumeAudioStreamDevice(d->stream);
    return d;
}

void za_dev_close(ZaDevice *d) {
    if (!d)
        return;
    SDL_DestroyAudioStream(d->stream);
    delete d;
}

void za_dev_pause(ZaDevice *d, bool paused) {
    if (paused)
        SDL_PauseAudioStreamDevice(d->stream);
    else
        SDL_ResumeAudioStreamDevice(d->stream);
}

void za_dev_set_volume(ZaDevice *d, float volume) {
    d->volume.store(volume < 0.0f ? 0.0f : volume > 1.0f ? 1.0f : volume);
}

uint64_t za_dev_played_ns(ZaDevice *d) {
    uint64_t given = d->frames_given.load();
    int queued_bytes = SDL_GetAudioStreamQueued(d->stream);
    uint64_t queued = queued_bytes > 0 ? static_cast<uint64_t>(queued_bytes) / 4 : 0;
    uint64_t played = given > queued ? given - queued : 0;
    return played * 1000000000ull / ZA_DEV_SAMPLE_RATE;
}

uint64_t za_dev_clock_source(void *user) {
    return za_dev_played_ns(static_cast<ZaDevice *>(user));
}
