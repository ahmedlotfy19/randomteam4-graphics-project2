// Sound effects through the Windows MCI API (winmm) - no external audio library needed
#pragma once
#include <string>

namespace Audio {
void init(const std::string& soundDir);              // opens every .wav the game uses
void play(const char* name);                         // restart + play once
void loop(const char* name, int volume = 1000);      // play repeatedly (volume 0..1000)
void stop(const char* name);
void shutdown();
}
