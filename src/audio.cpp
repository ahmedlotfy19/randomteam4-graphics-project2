#include "audio.h"
#include "gl_loader.h"   // windows.h
#include <mmsystem.h>
#include <set>
#include <cstdio>

namespace Audio {
static std::set<std::string> opened;

static bool cmd(const std::string& c) { return mciSendStringA(c.c_str(), nullptr, 0, nullptr) == 0; }

void init(const std::string& dir) {
    const char* names[] = {"footstep", "bump", "click", "light", "interact_slide", "interact_spin", "interact_pulse",
                           "interact_alarm", "scene", "horror_sting", "horror_loop", "ambient"};
    for (const char* n : names) {
        std::string path = dir + n + ".wav";
        for (auto& c : path) if (c == '/') c = '\\';
        // "mpegvideo" lets several sounds play at the same time and supports "repeat"
        if (cmd("open \"" + path + "\" type mpegvideo alias " + n) || cmd("open \"" + path + "\" type waveaudio alias " + n))
            opened.insert(n);
    }
}

void play(const char* n) {
    if (!opened.count(n)) return;
    cmd(std::string("play ") + n + " from 0");
}

void loop(const char* n, int volume) {
    if (!opened.count(n)) return;
    cmd(std::string("setaudio ") + n + " volume to " + std::to_string(volume));
    cmd(std::string("play ") + n + " from 0 repeat");
}

void stop(const char* n) {
    if (!opened.count(n)) return;
    cmd(std::string("stop ") + n);
}

void shutdown() {
    for (auto& n : opened) cmd("close " + n);
    opened.clear();
}
}
