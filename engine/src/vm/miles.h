// The part of the Miles Sound System 3.50F API that Ark of Time uses, reimplemented
// natively. The game calls the AIL_* functions linked into AOT.EXE (cdecl, arguments
// on the stack); the hooks replace them, so no DOS sound driver (.DIG) is needed.
//
// Samples are mixed into 22050 Hz stereo 16-bit as emulated time advances; the
// caller takes the mixed audio and plays it (SDL) or discards it (tests).
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "cpu.h"
#include "le.h"
#include "state.h"

class Miles {
public:
    static const int kOutRate = 22050;

    Miles(Cpu& cpu, const LeImage& img);

    // Mixes `ms` of audio and advances the timers.
    void advance(double ms);
    // A timer callback that is due, if any: callback(user) is a stdcall function.
    bool dueTimer(uint32_t& callback, uint32_t& user);

    std::function<void(const char*)> log;  // sample starts and streams, for debugging

    // Interleaved stereo frames mixed so far; the buffer is emptied.
    void takeAudio(std::vector<int16_t>& out);

    // Save states: samples (with their data), streams, timers; the mixed output is dropped.
    void save(StateWriter& w) const;
    bool load(StateReader& r);

private:
    enum Status { kFree = 1, kDone = 2, kPlaying = 4, kStopped = 8 };
    struct Sample {
        int status = kFree;
        int format = 0;  // 0 mono 8, 1 mono 16, 2 stereo 8, 3 stereo 16
        int flags = 0;   // 1 = signed 8-bit data
        int rate = 11025, volume = 127, pan = 64, loops = 1;
        std::vector<uint8_t> data;
        double pos = 0;  // in frames
        // double buffering (AIL_load_sample_buffer)
        bool streaming = false;
        std::vector<uint8_t> buf[2];
        bool loaded[2] = {false, false};
        int current = 0, nextLoad = 0;
        bool streamEnd = false;
    };
    struct Timer {
        bool used = false, running = false;
        uint32_t callback = 0, user = 0;
        double periodMs = 10, dueMs = 0;
    };

    void install();
    Sample* sample(uint32_t handle);
    uint32_t handleOf(int i) const { return kSampleBase + uint32_t(i) * 0x100; }
    void resetSample(Sample& s);
    const std::vector<uint8_t>& playing(const Sample& s) const;
    bool nextBlock(Sample& s);  // end of the current data: loop or move to the next buffer
    float frame(const Sample& s, size_t i, float& right) const;
    void mix(int frames);

    static const uint32_t kDriver = 0x13000, kSampleBase = 0x13100;
    static const int kSamples = 16, kTimers = 16;
    Cpu& cpu_;
    const LeImage& img_;
    Sample samples_[kSamples];
    Timer timers_[kTimers];
    int master_ = 127;
    double clockMs_ = 0, pendingFrames_ = 0;
    std::vector<int16_t> out_;
};
