#include "audio_player.h"

#include "scs_archive.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <vector>

namespace ets1 {
namespace {
JavaVM* gVm = nullptr;
jobject gPlayer = nullptr;
jobject gClickPlayer = nullptr;
bool gClickPrepared = false;
bool gClickEnabled = true;
int gClickVolume = 100;
bool gPrepared = false;
bool gEnabled = true;
int gVolume = 80;

void setError(std::string* error, const char* message) {
    if (error) *error = message;
}

class EnvScope {
public:
    explicit EnvScope(JavaVM* vm) : vm_(vm) {
        if (!vm_) return;
        const jint state = vm_->GetEnv(reinterpret_cast<void**>(&env_), JNI_VERSION_1_6);
        if (state == JNI_EDETACHED && vm_->AttachCurrentThread(&env_, nullptr) == JNI_OK)
            attached_ = true;
        else if (state != JNI_OK) env_ = nullptr;
    }
    ~EnvScope() { if (attached_ && vm_) vm_->DetachCurrentThread(); }
    JNIEnv* get() const { return env_; }
private:
    JavaVM* vm_ = nullptr;
    JNIEnv* env_ = nullptr;
    bool attached_ = false;
};

bool clearException(JNIEnv* env, std::string* error, const char* message) {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    setError(error, message);
    return true;
}

void releasePlayer(JNIEnv* env) {
    if (!gPlayer) { gPrepared = false; return; }
    jclass cls = env->GetObjectClass(gPlayer);
    if (cls) {
        jmethodID stop = env->GetMethodID(cls, "stop", "()V");
        if (stop) env->CallVoidMethod(gPlayer, stop);
        if (env->ExceptionCheck()) env->ExceptionClear();
        jmethodID release = env->GetMethodID(cls, "release", "()V");
        if (release) env->CallVoidMethod(gPlayer, release);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(cls);
    }
    env->DeleteGlobalRef(gPlayer);
    gPlayer = nullptr;
    gPrepared = false;
}

void applySettings(JNIEnv* env) {
    if (!gPlayer || !gPrepared) return;
    jclass cls = env->GetObjectClass(gPlayer);
    if (!cls) return;
    jmethodID setVolume = env->GetMethodID(cls, "setVolume", "(FF)V");
    if (setVolume) {
        const float volume = gEnabled ? static_cast<float>(gVolume) / 100.0f : 0.0f;
        env->CallVoidMethod(gPlayer, setVolume, volume, volume);
    }
    jmethodID isPlaying = env->GetMethodID(cls, "isPlaying", "()Z");
    jmethodID start = env->GetMethodID(cls, "start", "()V");
    jmethodID pause = env->GetMethodID(cls, "pause", "()V");
    if (isPlaying && start && pause) {
        const bool playing = env->CallBooleanMethod(gPlayer, isPlaying) == JNI_TRUE;
        if (gEnabled && !playing) env->CallVoidMethod(gPlayer, start);
        else if (!gEnabled && playing) env->CallVoidMethod(gPlayer, pause);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
}
} // namespace

bool startMusicFromBytes(JavaVM* vm, const std::vector<uint8_t>& bytes,
                         const std::string& extension, const std::string& cacheFile,
                         bool enabled, int volumePercent, std::string* error) {
    if (!vm) { setError(error, "Java VM is unavailable"); return false; }
    if (bytes.empty()) { setError(error, "Music archive entry is empty"); return false; }
    std::string ext=extension;
    std::transform(ext.begin(),ext.end(),ext.begin(),
                   [](unsigned char c){return static_cast<char>(std::tolower(c));});
    if (ext != ".ogg" && ext != ".mp3" && ext != ".wav") {
        setError(error, "Unsupported music extension (expected OGG, MP3 or WAV)");
        return false;
    }
    {
        std::ofstream out(cacheFile, std::ios::binary | std::ios::trunc);
        if (!out || !out.write(reinterpret_cast<const char*>(bytes.data()),
                               static_cast<std::streamsize>(bytes.size()))) {
            setError(error, "Unable to write temporary music file");
            return false;
        }
    }
    EnvScope scope(vm);
    JNIEnv* env = scope.get();
    if (!env) { setError(error, "Unable to attach native thread to Java VM"); return false; }
    releasePlayer(env);
    jclass cls = env->FindClass("android/media/MediaPlayer");
    if (!cls) {
        clearException(env,error,"Android MediaPlayer class is unavailable");
        setError(error,"Android MediaPlayer class is unavailable");
        return false;
    }
    jmethodID ctor = env->GetMethodID(cls, "<init>", "()V");
    jmethodID setDataSource = env->GetMethodID(cls, "setDataSource", "(Ljava/lang/String;)V");
    jmethodID prepare = env->GetMethodID(cls, "prepare", "()V");
    jmethodID setLooping = env->GetMethodID(cls, "setLooping", "(Z)V");
    jmethodID setAudioStreamType = env->GetMethodID(cls, "setAudioStreamType", "(I)V");
    if (!ctor || !setDataSource || !prepare || !setLooping || !setAudioStreamType ||
        clearException(env,error,"Android MediaPlayer methods are unavailable")) {
        env->DeleteLocalRef(cls);
        setError(error, "Android MediaPlayer methods are unavailable");
        return false;
    }
    jobject local = env->NewObject(cls, ctor);
    if (!local || clearException(env, error, "Could not create Android MediaPlayer")) {
        env->DeleteLocalRef(cls);
        return false;
    }
    // Explicitly route lobby music to Android's media/music stream. Some
    // vendor audio policies route an unspecified native MediaPlayer differently.
    env->CallVoidMethod(local, setAudioStreamType, static_cast<jint>(3)); // STREAM_MUSIC
    if (clearException(env, error, "Could not select Android music audio stream")) {
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    jstring path = env->NewStringUTF(cacheFile.c_str());
    env->CallVoidMethod(local, setDataSource, path);
    env->DeleteLocalRef(path);
    if (clearException(env, error, "MediaPlayer rejected the extracted music file")) {
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    env->CallVoidMethod(local, prepare);
    if (clearException(env, error, "Android could not decode the music file")) {
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    env->CallVoidMethod(local, setLooping, JNI_TRUE);
    if (clearException(env, error, "Could not enable music looping")) {
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    gPlayer = env->NewGlobalRef(local);
    env->DeleteLocalRef(local);
    env->DeleteLocalRef(cls);
    gVm = vm;
    gPrepared = gPlayer != nullptr;
    gEnabled = enabled;
    gVolume = std::max(0, std::min(100, volumePercent));
    if (gPrepared) applySettings(env);
    if (!gPrepared) setError(error, "Could not retain Android MediaPlayer instance");
    return gPrepared;
}

bool startMusicFromArchive(JavaVM* vm, ScsArchive& archive,
                           const std::string& entryPath,
                           const std::string& cacheFile,
                           bool enabled, int volumePercent,
                           std::string* error) {
    std::vector<uint8_t> bytes;
    if (!archive.readFile(entryPath, bytes, error)) return false;
    const size_t dot=entryPath.find_last_of('.');
    const std::string extension=dot==std::string::npos?"":entryPath.substr(dot);
    return startMusicFromBytes(vm,bytes,extension,cacheFile,enabled,volumePercent,error);
}

void syncMusicSettings(bool enabled, int volumePercent) {
    gEnabled = enabled;
    gVolume = std::max(0, std::min(100, volumePercent));
    if (!gVm || !gPlayer) return;
    EnvScope scope(gVm);
    if (scope.get()) applySettings(scope.get());
}

void stopMusic() {
    if (!gVm || !gPlayer) { gPlayer = nullptr; gPrepared = false; return; }
    EnvScope scope(gVm);
    if (scope.get()) releasePlayer(scope.get());
    else { gPlayer = nullptr; gPrepared = false; }
    gVm = nullptr;
}


bool prepareUiClickFromBytes(JavaVM* vm, const std::vector<uint8_t>& bytes,
                             const std::string& cacheFile, bool enabled,
                             int volumePercent, std::string* error) {
    if (!vm || bytes.empty()) { setError(error, "UI click audio or Java VM unavailable"); return false; }
    { std::ofstream out(cacheFile, std::ios::binary | std::ios::trunc);
      if (!out || !out.write(reinterpret_cast<const char*>(bytes.data()),
                             static_cast<std::streamsize>(bytes.size()))) {
          setError(error, "Unable to cache UI click sound"); return false;
      } }
    EnvScope scope(vm); JNIEnv* env=scope.get();
    if (!env) { setError(error, "Unable to attach UI audio thread"); return false; }
    if (gClickPlayer) {
        jclass old=env->GetObjectClass(gClickPlayer);
        if (old) { jmethodID release=env->GetMethodID(old,"release","()V");
            if(release) env->CallVoidMethod(gClickPlayer,release);
            if(env->ExceptionCheck()) env->ExceptionClear();
            env->DeleteLocalRef(old); }
        env->DeleteGlobalRef(gClickPlayer); gClickPlayer=nullptr; gClickPrepared=false;
    }
    jclass cls=env->FindClass("android/media/MediaPlayer");
    if (!cls) { clearException(env,error,"MediaPlayer unavailable for UI click"); return false; }
    jmethodID ctor=env->GetMethodID(cls,"<init>","()V");
    jmethodID setSource=env->GetMethodID(cls,"setDataSource","(Ljava/lang/String;)V");
    jmethodID prepare=env->GetMethodID(cls,"prepare","()V");
    jmethodID looping=env->GetMethodID(cls,"setLooping","(Z)V");
    jmethodID stream=env->GetMethodID(cls,"setAudioStreamType","(I)V");
    if(!ctor||!setSource||!prepare||!looping||!stream) {
        env->DeleteLocalRef(cls); setError(error,"MediaPlayer UI methods unavailable"); return false;
    }
    jobject local=env->NewObject(cls,ctor);
    jstring path=env->NewStringUTF(cacheFile.c_str());
    env->CallVoidMethod(local,stream,static_cast<jint>(3)); // STREAM_MUSIC, independent per-player volume
    env->CallVoidMethod(local,setSource,path); env->DeleteLocalRef(path);
    if(clearException(env,error,"Could not set click.ogg source")) {
        jmethodID release=env->GetMethodID(cls,"release","()V");
        if(release) env->CallVoidMethod(local,release);
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    env->CallVoidMethod(local,prepare);
    if(clearException(env,error,"Could not decode click.ogg")) {
        jmethodID release=env->GetMethodID(cls,"release","()V");
        if(release) env->CallVoidMethod(local,release);
        env->DeleteLocalRef(local); env->DeleteLocalRef(cls); return false;
    }
    env->CallVoidMethod(local,looping,JNI_FALSE);
    gClickPlayer=env->NewGlobalRef(local); env->DeleteLocalRef(local); env->DeleteLocalRef(cls);
    gVm=vm; gClickPrepared=gClickPlayer!=nullptr;
    gClickEnabled=enabled; gClickVolume=std::max(0,std::min(100,volumePercent));
    return gClickPrepared;
}
void syncUiClickSettings(bool enabled, int volumePercent) {
    gClickEnabled=enabled; gClickVolume=std::max(0,std::min(100,volumePercent));
}
void playUiClick() {
    if(!gVm||!gClickPlayer||!gClickPrepared||!gClickEnabled||gClickVolume<=0) return;
    EnvScope scope(gVm); JNIEnv* env=scope.get(); if(!env) return;
    jclass cls=env->GetObjectClass(gClickPlayer); if(!cls) return;
    jmethodID volume=env->GetMethodID(cls,"setVolume","(FF)V");
    jmethodID seek=env->GetMethodID(cls,"seekTo","(I)V");
    jmethodID start=env->GetMethodID(cls,"start","()V");
    if(volume&&seek&&start) {
        const float v=static_cast<float>(gClickVolume)/100.0f;
        env->CallVoidMethod(gClickPlayer,volume,v,v);
        env->CallVoidMethod(gClickPlayer,seek,static_cast<jint>(0));
        env->CallVoidMethod(gClickPlayer,start);
    }
    if(env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
}

bool musicIsPrepared() { return gPrepared; }
} // namespace ets1
