#pragma once

#include <jni.h>
#include <string>

namespace ets1 {
class ScsArchive;

// Decodes OGG/Vorbis, MP3 and WAV through Android's native MediaPlayer codecs.
bool startMusicFromArchive(JavaVM* vm, ScsArchive& archive,
                           const std::string& entryPath,
                           const std::string& cacheFile,
                           bool enabled, int volumePercent,
                           std::string* error = nullptr);
void syncMusicSettings(bool enabled, int volumePercent);
void stopMusic();
bool musicIsPrepared();
} // namespace ets1
