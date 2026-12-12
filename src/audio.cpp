// Sound effects using Windows MCI (Media Control Interface).
// MCI is controlled with text commands such as "play footstep from 0".
#include "audio.h"
#include "gl_loader.h"   // includes windows.h
#include <mmsystem.h>
#include <set>
#include <cstdio>

namespace Audio {

static std::set<std::string> loadedSounds;   // the sounds that opened successfully

// Sends one text command to MCI. Returns true if it worked.
static bool sendCommand(const std::string& command) {
    return mciSendStringA(command.c_str(), nullptr, 0, nullptr) == 0;
}

void init(const std::string& folder) {
    const char* names[] = {"footstep", "bump", "click", "light",
                           "interact_slide", "interact_spin", "interact_pulse", "interact_alarm",
                           "scene", "horror_sting", "horror_loop", "ambient"};

    for (const char* name : names) {
        std::string path = folder + name + ".wav";
        for (char& c : path) {
            if (c == '/') c = '\\';
        }

        // "mpegvideo" lets several sounds play at the same time and supports "repeat";
        // "waveaudio" is the fallback if it is not available
        bool opened = sendCommand("open \"" + path + "\" type mpegvideo alias " + name);
        if (!opened) opened = sendCommand("open \"" + path + "\" type waveaudio alias " + name);
        if (opened) loadedSounds.insert(name);
    }
}

// Plays a sound once from the beginning.
void play(const char* name) {
    if (!loadedSounds.count(name)) return;
    sendCommand(std::string("play ") + name + " from 0");
}

// Plays a sound over and over. Volume goes from 0 to 1000.
void loop(const char* name, int volume) {
    if (!loadedSounds.count(name)) return;
    sendCommand(std::string("setaudio ") + name + " volume to " + std::to_string(volume));
    sendCommand(std::string("play ") + name + " from 0 repeat");
}

void stop(const char* name) {
    if (!loadedSounds.count(name)) return;
    sendCommand(std::string("stop ") + name);
}

void shutdown() {
    for (const std::string& name : loadedSounds) sendCommand("close " + name);
    loadedSounds.clear();
}

}   // namespace Audio
