#include "miles.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

// Entry points of the AIL_* API wrappers in AOT.EXE (code link addresses). Each was
// found from the trace string it prints ("AIL_start_sample(0x%X)"...).
namespace {
const uint32_t kStartup = 0x56B90, kShutdown = 0x56600, kSetPreference = 0x563F0;
const uint32_t kInstallDigIni = 0x54ED0, kUninstallDig = 0x54D10;
const uint32_t kAllocateSample = 0x54C10, kReleaseSample = 0x54A40, kInitSample = 0x54990;
const uint32_t kSetSampleAddress = 0x547A0, kSetSampleType = 0x546D0;
const uint32_t kStartSample = 0x54620, kStopSample = 0x54570, kResumeSample = 0x544C0, kEndSample = 0x54410;
const uint32_t kSetRate = 0x54350, kSetVolume = 0x54290, kSetPan = 0x541D0, kSetLoopCount = 0x54110;
const uint32_t kSampleStatus = 0x53F40, kSampleVolume = 0x53D40, kSetMasterVolume = 0x53A80;
const uint32_t kMinBufferSize = 0x535E0, kBufferReady = 0x534E0, kLoadBuffer = 0x533F0;
const uint32_t kSetSamplePosition = 0x531F0;
const uint32_t kRegisterTimer = 0x55A50, kSetTimerPeriod = 0x55880, kSetTimerFrequency = 0x557C0;
const uint32_t kSetTimerDivisor = 0x55700, kInterruptDivisor = 0x55620;
const uint32_t kStartTimer = 0x55570, kStopTimer = 0x55440, kReleaseTimer = 0x55310;

const double kPit = 1193182.0;
}  // namespace

Miles::Miles(Cpu& cpu, const LeImage& img) : cpu_(cpu), img_(img) { install(); }

Miles::Sample* Miles::sample(uint32_t handle) {
    if (handle < kSampleBase) return nullptr;
    const uint32_t i = (handle - kSampleBase) / 0x100;
    if (i >= uint32_t(kSamples) || (handle - kSampleBase) % 0x100) return nullptr;
    // like Miles, a released handle stays usable (the game re-inits it after releasing)
    return &samples_[i];
}

void Miles::resetSample(Sample& s) {
    s.status = kDone;
    s.format = 0;
    s.flags = 0;
    s.rate = 11025;
    s.volume = 127;
    s.pan = 64;
    s.loops = 1;
    s.data.clear();
    s.pos = 0;
    s.streaming = false;
    s.buf[0].clear();
    s.buf[1].clear();
    s.loaded[0] = s.loaded[1] = false;
    s.current = s.nextLoad = 0;
    s.streamEnd = false;
}

void Miles::install() {
    Cpu& c = cpu_;
    auto arg = [&c](int i) { return c.stackArg(i); };
    auto ret = [&c](uint32_t v) { c.r[EAX] = v; };
    auto def = [&](uint32_t link, Cpu::Hook fn) { c.hook(img_.code(link), std::move(fn), 0); };
    auto withSample = [this, arg](std::function<void(Sample&)> fn) {
        return [this, arg, fn](Cpu&) {
            if (Sample* s = sample(arg(0))) fn(*s);
        };
    };

    def(kStartup, [ret](Cpu&) { ret(0); });
    def(kShutdown, [ret](Cpu&) { ret(0); });
    def(kSetPreference, [ret](Cpu&) { ret(0); });
    // AIL_install_DIG_INI(DIG_DRIVER **dig): AIL_INIT_SUCCESS
    def(kInstallDigIni, [this, arg, ret](Cpu&) {
        cpu_.mem.w32(arg(0), kDriver);
        ret(0);
    });
    def(kUninstallDig, [ret](Cpu&) { ret(0); });
    def(kAllocateSample, [this, ret](Cpu&) {
        for (int i = 0; i < kSamples; i++)
            if (samples_[i].status == kFree) {
                resetSample(samples_[i]);
                ret(handleOf(i));
                return;
            }
        ret(0);
    });
    def(kReleaseSample, [this, arg](Cpu&) {
        if (Sample* s = sample(arg(0))) {
            resetSample(*s);
            s->status = kFree;
        }
    });
    def(kInitSample, withSample([this](Sample& s) { resetSample(s); }));
    def(kSetSampleAddress, withSample([this, arg](Sample& s) {
        const uint32_t addr = arg(1), len = arg(2);
        const uint8_t* p = cpu_.mem.ptr(addr, len);
        s.data.assign(p, p ? p + len : p);
        s.streaming = false;
        s.pos = 0;
    }));
    def(kSetSampleType, withSample([arg](Sample& s) {
        s.format = int(arg(1)) & 3;
        s.flags = int(arg(2));
    }));
    def(kStartSample, withSample([this](Sample& s) {
        if (log) {
            char b[160];
            std::snprintf(b, sizeof b, "miles: start %d byte, formato %d/%d, %d Hz, vol %d, pan %d, cicli %d", int(s.data.size()),
                          s.format, s.flags, s.rate, s.volume, s.pan, s.loops);
            log(b);
        }
        s.pos = 0;
        s.status = s.data.empty() ? kDone : kPlaying;
    }));
    def(kStopSample, withSample([](Sample& s) {
        if (s.status == kPlaying) s.status = kStopped;
    }));
    def(kResumeSample, withSample([](Sample& s) {
        if (s.status == kStopped) s.status = kPlaying;
    }));
    def(kEndSample, withSample([](Sample& s) {
        if (s.status != kFree) s.status = kDone;
        s.loaded[0] = s.loaded[1] = false;
    }));
    def(kSetRate, withSample([arg](Sample& s) { s.rate = std::max(1, int(arg(1))); }));
    def(kSetVolume, withSample([arg](Sample& s) { s.volume = std::clamp(int(arg(1)), 0, 127); }));
    def(kSetPan, withSample([arg](Sample& s) { s.pan = std::clamp(int(arg(1)), 0, 127); }));
    def(kSetLoopCount, withSample([arg](Sample& s) { s.loops = int(arg(1)); }));
    def(kSampleStatus, [this, arg, ret](Cpu&) {
        Sample* s = sample(arg(0));
        ret(s ? uint32_t(s->status) : uint32_t(kFree));
    });
    def(kSampleVolume, [this, arg, ret](Cpu&) {
        Sample* s = sample(arg(0));
        ret(s ? uint32_t(s->volume) : 0);
    });
    def(kSetMasterVolume, [this, arg](Cpu&) { master_ = std::clamp(int(arg(1)), 0, 127); });
    def(kSetSamplePosition, withSample([arg](Sample& s) {
        const int bytesPerFrame = ((s.format & 1) ? 2 : 1) * ((s.format & 2) ? 2 : 1);
        s.pos = double(arg(1) / uint32_t(bytesPerFrame));
    }));
    // double buffering
    def(kMinBufferSize, [ret](Cpu&) { ret(0x2000); });
    def(kBufferReady, [this, arg, ret](Cpu&) {
        Sample* s = sample(arg(0));
        if (!s) return ret(uint32_t(-1));
        if (!s->streaming) {  // first use after AIL_init_sample
            s->loaded[0] = s->loaded[1] = false;
            s->nextLoad = 0;
        }
        ret(s->loaded[s->nextLoad] ? uint32_t(-1) : uint32_t(s->nextLoad));
    });
    def(kLoadBuffer, withSample([this, arg](Sample& s) {
        const int n = int(arg(1)) & 1;
        const uint32_t addr = arg(2), len = arg(3);
        if (!s.streaming) {
            s.streaming = true;
            s.loaded[0] = s.loaded[1] = false;
            s.current = n;
            s.pos = 0;
        }
        if (len == 0) {
            s.streamEnd = true;
            return;
        }
        const uint8_t* p = cpu_.mem.ptr(addr, len);
        s.buf[n].assign(p, p ? p + len : p);
        s.loaded[n] = true;
        s.nextLoad = n ^ 1;
        if (s.status != kPlaying && s.status != kStopped) {
            if (log) {
                char b[160];
                std::snprintf(b, sizeof b, "miles: flusso, formato %d/%d, %d Hz, vol %d, blocchi da %u byte", s.format, s.flags,
                              s.rate, s.volume, len);
                log(b);
            }
            s.status = kPlaying;
            s.current = n;
            s.pos = 0;
        }
    }));
    // timers
    def(kRegisterTimer, [this, arg, ret](Cpu&) {
        for (int i = 0; i < kTimers; i++)
            if (!timers_[i].used) {
                timers_[i] = Timer{};
                timers_[i].used = true;
                timers_[i].callback = arg(0);
                ret(uint32_t(i));
                return;
            }
        ret(uint32_t(-1));
    });
    auto timer = [this](uint32_t h) { return h < uint32_t(kTimers) && timers_[h].used ? &timers_[h] : nullptr; };
    def(kSetTimerPeriod, [arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) t->periodMs = std::max(1u, arg(1)) / 1000.0;
    });
    def(kSetTimerFrequency, [arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) t->periodMs = 1000.0 / std::max(1u, arg(1));
    });
    def(kSetTimerDivisor, [arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) t->periodMs = (arg(1) ? arg(1) : 65536u) * 1000.0 / kPit;
    });
    // divisor of the fastest running timer, which drives the hardware interrupt
    def(kInterruptDivisor, [this, ret](Cpu&) {
        double ms = 1000.0 / 18.2065;
        for (const Timer& t : timers_)
            if (t.used && t.running) ms = std::min(ms, t.periodMs);
        ret(uint32_t(ms * kPit / 1000.0 + 0.5));
    });
    def(kStartTimer, [this, arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) {
            t->running = true;
            t->dueMs = clockMs_ + t->periodMs;
        }
    });
    def(kStopTimer, [arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) t->running = false;
    });
    def(kReleaseTimer, [arg, timer](Cpu&) {
        if (Timer* t = timer(arg(0))) *t = Timer{};
    });
}

bool Miles::dueTimer(uint32_t& callback, uint32_t& user) {
    for (Timer& t : timers_)
        if (t.used && t.running && clockMs_ >= t.dueMs) {
            // never more than a short burst behind (e.g. after a long hook)
            t.dueMs = std::max(t.dueMs + t.periodMs, clockMs_ - 4 * t.periodMs);
            callback = t.callback;
            user = t.user;
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- mixer

const std::vector<uint8_t>& Miles::playing(const Sample& s) const { return s.streaming ? s.buf[s.current] : s.data; }

bool Miles::nextBlock(Sample& s) {
    if (s.streaming) {
        s.loaded[s.current] = false;
        s.current ^= 1;
        s.pos = 0;
        if (s.loaded[s.current]) return true;
        s.status = kDone;  // starved or at the end of the stream
        s.streaming = false;
        s.loaded[0] = s.loaded[1] = false;
        return false;
    }
    if (!s.data.empty() && (s.loops == 0 || --s.loops > 0)) {
        s.pos = 0;
        return true;
    }
    s.status = kDone;
    return false;
}

float Miles::frame(const Sample& s, size_t i, float& right) const {
    const std::vector<uint8_t>& d = playing(s);
    const bool wide = s.format & 1, stereo = s.format & 2;
    auto at = [&](size_t k) -> float {
        if (wide) return float(int16_t(d[2 * k] | (d[2 * k + 1] << 8))) / 32768.0f;
        return (s.flags & 1) ? float(int8_t(d[k])) / 128.0f : float(int(d[k]) - 128) / 128.0f;
    };
    if (stereo) {
        right = at(2 * i + 1);
        return at(2 * i);
    }
    right = at(i);
    return right;
}

void Miles::mix(int frames) {
    std::vector<float> acc(size_t(frames) * 2, 0.0f);
    for (Sample& s : samples_) {
        if (s.status != kPlaying) continue;
        const float gain = float(s.volume) / 127.0f;
        const float gl = gain * std::min(1.0f, float(127 - s.pan) / 63.0f);
        const float gr = gain * std::min(1.0f, float(s.pan) / 64.0f);
        const double step = double(s.rate) / kOutRate;
        const int bytesPerFrame = ((s.format & 1) ? 2 : 1) * ((s.format & 2) ? 2 : 1);
        for (int f = 0; f < frames; f++) {
            size_t n = playing(s).size() / size_t(bytesPerFrame);
            while (size_t(s.pos) >= n) {
                if (!nextBlock(s)) break;
                n = playing(s).size() / size_t(bytesPerFrame);
            }
            if (s.status != kPlaying) break;
            float r;
            const float l = frame(s, size_t(s.pos), r);
            acc[2 * f] += l * gl;
            acc[2 * f + 1] += r * gr;
            s.pos += step;
        }
    }
    const float m = float(master_) / 127.0f * 32767.0f;
    for (float v : acc) out_.push_back(int16_t(std::clamp(v * m, -32768.0f, 32767.0f)));
}

void Miles::advance(double ms) {
    clockMs_ += ms;
    pendingFrames_ += ms * kOutRate / 1000.0;
    const int frames = int(pendingFrames_);
    if (frames <= 0) return;
    pendingFrames_ -= frames;
    mix(frames);
    // nobody is taking the audio (tests): keep at most one second
    if (out_.size() > size_t(kOutRate) * 4) out_.erase(out_.begin(), out_.end() - kOutRate * 2);
}

void Miles::takeAudio(std::vector<int16_t>& out) {
    out.insert(out.end(), out_.begin(), out_.end());
    out_.clear();
}

// ---------------------------------------------------------------- save states

void Miles::save(StateWriter& w) const {
    w.put(uint32_t(kSamples));
    for (const Sample& s : samples_) {
        w.put(s.status);
        w.put(s.format);
        w.put(s.flags);
        w.put(s.rate);
        w.put(s.volume);
        w.put(s.pan);
        w.put(s.loops);
        w.vec(s.data);
        w.put(s.pos);
        w.put(s.streaming);
        for (int b = 0; b < 2; b++) {
            w.vec(s.buf[b]);
            w.put(s.loaded[b]);
        }
        w.put(s.current);
        w.put(s.nextLoad);
        w.put(s.streamEnd);
    }
    w.put(uint32_t(kTimers));
    for (const Timer& t : timers_) w.put(t);
    w.put(master_);
    w.put(clockMs_);
    w.put(pendingFrames_);
}

bool Miles::load(StateReader& r) {
    if (r.get<uint32_t>() != uint32_t(kSamples)) return false;
    for (Sample& s : samples_) {
        r.get(s.status);
        r.get(s.format);
        r.get(s.flags);
        r.get(s.rate);
        r.get(s.volume);
        r.get(s.pan);
        r.get(s.loops);
        r.vec(s.data);
        r.get(s.pos);
        r.get(s.streaming);
        for (int b = 0; b < 2; b++) {
            r.vec(s.buf[b]);
            r.get(s.loaded[b]);
        }
        r.get(s.current);
        r.get(s.nextLoad);
        r.get(s.streamEnd);
    }
    if (r.get<uint32_t>() != uint32_t(kTimers)) return false;
    for (Timer& t : timers_) r.get(t);
    r.get(master_);
    r.get(clockMs_);
    r.get(pendingFrames_);
    out_.clear();
    return r.ok();
}
