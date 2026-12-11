// What the game expects from DOS, DOS/4GW (DPMI), the BIOS and the hardware,
// reimplemented natively for the emulated AOT.EXE.
#pragma once

#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "cpu.h"
#include "le.h"
#include "miles.h"

#include <memory>

class DosHost {
public:
    // gameDir: the original files (read only). saveDir: where files the game creates go.
    DosHost(Cpu& cpu, const LeImage& img, std::string gameDir, std::string saveDir);

    // Prepares PSP, environment, selectors and registers to start at the LE entry point.
    void boot(const std::string& commandTail = "");

    // Advances emulated time and delivers due hardware interrupts (timer, keyboard).
    void advance(double ms);
    void keyEvent(uint8_t scancode);  // set 1 make code; | 0x80 for release
    void mouseEvent(int x, int y, int buttons);  // screen pixels; buttons: 1 left, 2 right, 4 middle

    bool exited() const { return exited_; }
    int exitCode() const { return exitCode_; }

    // Screen (640x480 RGB555 once the game sets its VESA mode).
    int screenW() const { return vgaMode13_ ? 320 : vesaW_; }
    int screenH() const { return vgaMode13_ ? 200 : vesaH_; }
    bool graphics() const { return vesaMode_ != 0 || vgaMode13_; }
    const uint16_t* screen();

    // Settings written to AOT.INI (normally created by the installer) when it is missing.
    // Text language: E, I, F, G (D), S, J; 0 keeps what AOT.INI says (English by default).
    // Speech exists only in the language of the CD (English here).
    char language = 0;
    static int languageIndex(char letter);
    // Subtitles in the movies from the start. The game shows them only without sound
    // (F1 toggles them): useful when the texts are not in the language of the speech.
    bool movieSubtitles = false;
    bool sound = true;  // music, effects and speech through the native Miles API (vm/miles.*)
    // Mixed audio (22050 Hz, stereo, 16-bit) produced since the last call.
    void takeAudio(std::vector<int16_t>& out) {
        if (miles_) miles_->takeAudio(out);
    }
    // Save states of the whole machine: CPU, memory, this host (open files, timers, video,
    // mouse) and Miles. Call between instructions (between Cpu::step calls). A state only
    // loads into the same AOT.EX_ booted with the same sound setting; on failure err says
    // why and, if the state was already being applied, the machine must be booted again.
    void saveState(std::vector<uint8_t>& out) const;
    bool loadState(const std::vector<uint8_t>& in, std::string& err);
    double emulatedMs() const { return clockMs_; }

    std::function<void(const std::string&)> log;  // DOS calls, unhandled services
    bool verbose = false;

private:
    struct Regs {  // real-mode call structure of DPMI 0300h
        uint32_t edi, esi, ebp, ebx, edx, ecx, eax;
        uint16_t flags, es, ds;
    };

    bool onInt(int n);
    uint32_t onIO(uint16_t port, int size, bool write, uint32_t value);
    bool int21();
    bool int31();
    bool realInt(int n, Regs& r, bool protectedMode);
    bool video(Regs& r);
    bool mouse(Regs& r);
    void setCarry(bool c) { cpu_.flags = c ? (cpu_.flags | 1) : (cpu_.flags & ~1u); }
    uint32_t dsLinear(uint32_t off) const { return cpu_.selectorBase(cpu_.sreg[Cpu::DS_]) + off; }
    uint32_t esLinear(uint32_t off) const { return cpu_.selectorBase(cpu_.sreg[Cpu::ES_]) + off; }
    void note(const char* fmt, ...);

    void writeIni();
    std::string hostPath(const std::string& dosPath, bool forWrite) const;
    uint32_t heapAlloc(uint32_t size);
    bool heapFree(uint32_t addr);
    uint32_t dosAlloc(uint32_t paragraphs);
    uint16_t newSelector(uint32_t base);
    void setBank(int bank);

    Cpu& cpu_;
    Memory& mem_;
    const LeImage& img_;
    std::string gameDir_, saveDir_;

    bool exited_ = false;
    int exitCode_ = 0;

    struct OpenFile {
        FILE* f;
        std::string path;  // host path, reopened by loadState
        bool write;
    };
    std::map<int, OpenFile> files_;
    uint32_t imageHash_ = 0;  // code of AOT.EX_ as loaded, before any patch (save states)
    std::map<uint32_t, uint32_t> heap_;  // block address -> size
    uint32_t dosTop_;
    uint16_t nextSelector_ = 0x100;
    uint32_t dta_ = 0;
    std::vector<std::string> findList_;
    size_t findPos_ = 0;

    struct Vector {
        uint16_t sel;
        uint32_t off;
    };
    std::map<int, Vector> pmVectors_;
    std::map<int, uint32_t> rmVectors_;

    // hardware
    double clockMs_ = 0, nextTimerMs_ = 0;
    double timerPeriodMs_ = 1000.0 / 18.2065;
    uint16_t pitDivisor_ = 0;
    int pitLatch_ = 0;       // next byte of the divisor being written
    uint16_t pitRead_ = 0;   // latched counter
    int pitReadByte_ = 0;    // next byte of the latched counter to read
    std::deque<uint8_t> keys_;
    uint8_t lastScan_ = 0;
    int mouseX_ = 320, mouseY_ = 240, mouseButtons_ = 0;
    int mouseMinX_ = 0, mouseMaxX_ = 639, mouseMinY_ = 0, mouseMaxY_ = 479;
    uint32_t vsyncToggle_ = 0;

    // int 33h function 0Ch event handler (protected-mode far procedure)
    uint16_t mouseHandlerSel_ = 0;
    uint32_t mouseHandlerOff_ = 0, mouseHandlerMask_ = 0;
    // Events not yet delivered, one per handler call: the game's handler looks at the
    // button state passed with each call, so a quick click must arrive as two calls.
    struct MouseEvent {
        uint32_t cond;
        int x, y, buttons;
    };
    std::deque<MouseEvent> mouseQueue_;
    int inX_ = 320, inY_ = 240, inButtons_ = 0;  // latest host state
    bool deliverMouse();
    void saveForCallback();  // iret frame and registers, restored by the stub at kCallbackRet
    std::unique_ptr<Miles> miles_;

    // VGA mode 13h and DAC palette
    bool vgaMode13_ = false;
    uint8_t dac_[768] = {};
    int dacWrite_ = 0, dacRead_ = 0;

    // VESA
    int vesaMode_ = 0, vesaW_ = 640, vesaH_ = 480, bank_ = 0;
    std::vector<uint8_t> vram_;
    std::vector<uint16_t> screen_;
};
