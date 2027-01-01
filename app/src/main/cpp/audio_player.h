#pragma once

#include <jni.h>
#include <string>
#include <vector>
#include <cstdint>

namespace ets1 {
class ScsArchive;

// Decodes OGG/Vorbis, MP3 and WAV through Android's native MediaPlayer codecs.
bool startMusicFromBytes(JavaVM* vm, const std::vector<uint8_t>& bytes,
                         const std::string& extension, const std::string& cacheFile,
                         bool enabled, int volumePercent, std::string* error = nullptr);
bool startMusicFromArchive(JavaVM* vm, ScsArchive& archive,
                           const std::string& entryPath,
                           const std::string& cacheFile,
                           bool enabled, int volumePercent,
                           std::string* error = nullptr);
void syncMusicSettings(bool enabled, int volumePercent);
bool prepareUiClickFromBytes(JavaVM* vm, const std::vector<uint8_t>& bytes,
                             const std::string& cacheFile, bool enabled,
                             int volumePercent, std::string* error = nullptr);
void syncUiClickSettings(bool enabled, int volumePercent);
void playUiClick();
void stopMusic();
bool musicIsPrepared();
} // namespace ets1
