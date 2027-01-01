#include <unistd.h>
#include <jni.h>
#include <atomic>
#include <thread>
#include <android_native_app_glue.h>
#include <android/log.h>
#include <android/input.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <string>
#include <cstdio>
#include "renderer.h"
#include "audio_player.h"
#include "graphics_settings.h"
#include "scs_archive.h"
#include "scs_material.h"
#include "scs_model.h"
#include "truck_interior.h"
#include "scs_asset_catalog.h"
#include "storage_paths.h"
#include "session_controller.h"
#include "profile_store.h"
#include "gl_texture.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <cctype>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cstring>
#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>

#define LOG_TAG "ETS1Android"

static std::string normalizedAssetPath(std::string path) {
    std::string result;
    result.reserve(path.size());
    bool previousSlash = false;
    for (unsigned char ch : path) {
        if (ch == '\\' || ch == '/') {
            if (!previousSlash && !result.empty()) result.push_back('/');
            previousSlash = true;
        } else {
            result.push_back(static_cast<char>(std::tolower(ch)));
            previousSlash = false;
        }
    }
    while (!result.empty() && result.front() == '/') result.erase(result.begin());
    while (!result.empty() && result.back() == '/') result.pop_back();
    return result;
}

static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;
static EGLContext context = EGL_NO_CONTEXT;
static ets1::GraphicsSettings graphicsSettings;
static std::string graphicsConfigPath;
static ets1::StoragePaths storagePaths;
static std::mutex logMutex;
static int crashLogFd = -1;

static void writeAppLog(int priority, const char* format, ...) {
    char message[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    __android_log_print(priority, LOG_TAG, "%s", message);
    std::lock_guard<std::mutex> lock(logMutex);
    if (storagePaths.log.empty()) return;
    FILE* file = std::fopen(storagePaths.log.c_str(), "ab");
    if (!file) return;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::fprintf(file, "[%s] %s %s\n", stamp,
                 priority >= ANDROID_LOG_ERROR ? "E" :
                 priority >= ANDROID_LOG_WARN ? "W" :
                 priority >= ANDROID_LOG_INFO ? "I" : "D", message);
    std::fflush(file);
    std::fclose(file);
}

static void fatalSignalHandler(int signalNumber, siginfo_t*, void*) {
    if (crashLogFd >= 0) {
        static const char prefix[] = "\n[FATAL] Native crash signal ";
        (void)::write(crashLogFd, prefix, sizeof(prefix) - 1);
        char digits[16];
        size_t count = 0;
        unsigned int value = static_cast<unsigned int>(signalNumber);
        do { digits[count++] = static_cast<char>('0' + value % 10); value /= 10; } while (value && count < sizeof(digits));
        while (count) (void)::write(crashLogFd, &digits[--count], 1);
        static const char suffix[] = ". Android tombstone contains native backtrace.\n";
        (void)::write(crashLogFd, suffix, sizeof(suffix) - 1);
    }
    _exit(128 + signalNumber);
}

static void installCrashLogging() {
    if (!storagePaths.log.empty()) crashLogFd = ::open(storagePaths.log.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0600);
    struct sigaction action{};
    action.sa_sigaction = fatalSignalHandler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO;
    const int signals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
    for (int signalNumber : signals) sigaction(signalNumber, &action, nullptr);
    std::set_terminate([]() {
        writeAppLog(ANDROID_LOG_FATAL, "Unhandled C++ exception: std::terminate");
        std::abort();
    });
}

#define LOGI(...) writeAppLog(ANDROID_LOG_INFO, __VA_ARGS__)
#define LOGE(...) writeAppLog(ANDROID_LOG_ERROR, __VA_ARGS__)

static ets1::ScsArchive gameArchive;
static JavaVM* javaVm = nullptr;
static std::chrono::steady_clock::time_point appWindowStart{};
static ets1::AssetCatalog assetCatalog;
static ets1::SessionController sessionController;
static GLuint diagnosticTexture = 0;

static void refreshSaveSlots() {
    std::vector<std::string> slots;
    if (!storagePaths.save.empty()) {
        DIR* directory = opendir(storagePaths.save.c_str());
        if (directory) {
            while (dirent* entry = readdir(directory)) {
                if (entry->d_name[0] == '.') continue;
                slots.emplace_back(entry->d_name);
            }
            closedir(directory);
            std::sort(slots.begin(), slots.end());
        }
    }
    ets1::setSaveGameSlots(slots);
}

static bool removeSaveEntryRecursive(const std::string& path) {
    struct stat info {};
    if (lstat(path.c_str(), &info) != 0) return false;

    // Do not follow symlinks while deleting a save slot.
    if (!S_ISDIR(info.st_mode) || S_ISLNK(info.st_mode))
        return unlink(path.c_str()) == 0;

    DIR* directory = opendir(path.c_str());
    if (!directory) return false;
    bool success = true;
    while (dirent* entry = readdir(directory)) {
        if (std::strcmp(entry->d_name, ".") == 0 ||
            std::strcmp(entry->d_name, "..") == 0) continue;
        if (!removeSaveEntryRecursive(path + "/" + entry->d_name))
            success = false;
    }
    closedir(directory);
    return success && rmdir(path.c_str()) == 0;
}

static int32_t handleInput(android_app*, AInputEvent* event) {
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    if (action != AMOTION_EVENT_ACTION_DOWN &&
        action != AMOTION_EVENT_ACTION_MOVE &&
        action != AMOTION_EVENT_ACTION_UP) return 0;
    const int rendererAction = action == AMOTION_EVENT_ACTION_DOWN ? 0 :
                               action == AMOTION_EVENT_ACTION_MOVE ? 2 : 1;
    ets1::handleTouch(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0),
                      rendererAction, graphicsSettings);
    if (action == AMOTION_EVENT_ACTION_DOWN)
        ets1::playUiClick();
    if (action != AMOTION_EVENT_ACTION_UP) return 1;
    ets1::syncMusicSettings(graphicsSettings.musicEnabled,
                            graphicsSettings.musicVolume * graphicsSettings.masterVolume / 100);
    ets1::syncUiClickSettings(graphicsSettings.soundEffectsEnabled,
                              graphicsSettings.effectsVolume * graphicsSettings.masterVolume / 100);
    if (ets1::consumeDeleteSaveRequest()) {
        const size_t index = ets1::selectedSaveGameIndex();
        std::vector<std::string> current;
        if (!storagePaths.save.empty()) {
            DIR* dir = opendir(storagePaths.save.c_str());
            if (dir) {
                while (dirent* e = readdir(dir)) if (e->d_name[0] != '.') current.emplace_back(e->d_name);
                closedir(dir);
                std::sort(current.begin(), current.end());
            }
        }
        if (index < current.size() && current[index] != "." && current[index] != ".." &&
            current[index].find('/') == std::string::npos &&
            current[index].find('\\') == std::string::npos) {
            const std::string target = storagePaths.save + "/" + current[index];
            if (removeSaveEntryRecursive(target)) {
                LOGI("Deleted save slot: %s", current[index].c_str());
                ets1::appendGameLog(storagePaths, "Deleted save slot: " + current[index]);
            } else {
                LOGE("Could not fully delete save slot: %s", current[index].c_str());
                ets1::appendGameLog(storagePaths, "ERROR: Could not delete save slot: " + current[index]);
            }
        }
        refreshSaveSlots();
    }
    std::string requestedProfile;
    if (ets1::consumeProfileSelectionRequest(requestedProfile)) {
        ets1::ProfileStore profiles(storagePaths.root + "/profiles");
        std::string profileError;
        if (profiles.select(requestedProfile, &profileError)) {
            ets1::DriverProfile active;
            ets1::CareerState career;
            if (profiles.active(active, &profileError) && profiles.loadCareer(active.id, career, &profileError)) {
                LOGI("Selected profile %s: money=%d xp=%d truck=%d city=%s", active.displayName.c_str(), career.money, career.experience, career.truckId, career.currentCity.c_str());
                ets1::appendGameLog(storagePaths, "Selected profile: " + active.displayName);
            } else {
                LOGE("Profile selected but career state could not be loaded: %s", profileError.c_str());
                ets1::appendGameLog(storagePaths, "WARNING: profile career state unavailable: " + profileError);
            }
        } else {
            LOGE("Could not select profile: %s", profileError.c_str());
            ets1::appendGameLog(storagePaths, "ERROR: profile selection failed: " + profileError);
        }
        const auto items = profiles.list();
        ets1::DriverProfile active;
        const std::string activeId = profiles.active(active) ? active.id : std::string();
        ets1::setDriverProfiles(items, activeId);
    }
    if (ets1::consumeNewProfileRequest()) {
        // Port-owned starter profile; proprietary ETS1 .sii decoding remains separate.
        ets1::ProfileStore profiles(storagePaths.root + "/profiles");
        const auto existing = profiles.list();
        const std::string profileName = "Driver " + std::to_string(existing.size() + 1);
        ets1::DriverProfile created;
        std::string profileError;
        if (profiles.create(profileName, created, &profileError) &&
            profiles.select(created.id, &profileError)) {
            ets1::CareerState starter;
            starter.money = 10000;
            starter.experience = 0;
            starter.truckId = 0;
            starter.currentCity = "London";
            if (profiles.saveCareer(created.id, starter, &profileError)) {
                LOGI("Created and selected Android career profile: %s", created.displayName.c_str());
                ets1::appendGameLog(storagePaths, "Created Android career profile: " + created.displayName);
            } else {
                LOGE("Profile created but starter career save failed: %s", profileError.c_str());
                ets1::appendGameLog(storagePaths, "WARNING: starter career save failed: " + profileError);
            }
        } else {
            LOGE("Could not create Android career profile: %s", profileError.c_str());
            ets1::appendGameLog(storagePaths, "ERROR: profile creation failed: " + profileError);
        }
        const auto items = profiles.list();
        ets1::DriverProfile active;
        const std::string activeId = profiles.active(active) ? active.id : std::string();
        ets1::setDriverProfiles(items, activeId);
    }
    if (ets1::consumeLoadSaveRequest()) {
        LOGI("Load requested, but ETS1 save parser/game-state restore is not implemented yet");
        ets1::appendGameLog(storagePaths, "Load requested: save parser/game-state restore is not implemented");
    }
    const std::string selectedAsset = ets1::takeSelectedAssetPath();
    if (!selectedAsset.empty()) {
        const size_t dot = selectedAsset.find_last_of('.');
        std::string extension = dot == std::string::npos ? "" : selectedAsset.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (extension == ".dds") {
            if (diagnosticTexture != 0) {
                ets1::destroyGlTexture(diagnosticTexture);
                diagnosticTexture = 0;
                ets1::setDiagnosticTexture(0);
            }
            ets1::DecodedTexture decoded;
            std::string textureError;
            if (ets1::loadDdsRgba8(gameArchive, selectedAsset, decoded, &textureError)) {
                diagnosticTexture = ets1::uploadDdsTexture(decoded, &textureError);
                if (diagnosticTexture != 0) {
                    ets1::setDiagnosticTexture(diagnosticTexture);
                    LOGI("Asset browser preview: %s (%ux%u)", selectedAsset.c_str(),
                         decoded.info.width, decoded.info.height);
                    ets1::appendGameLog(storagePaths, "Asset browser preview: " + selectedAsset);
                } else {
                    LOGE("Asset preview upload failed: %s", textureError.c_str());
                }
            } else {
                LOGE("Asset preview decode failed for %s: %s", selectedAsset.c_str(), textureError.c_str());
            }
        } else {
            LOGI("Asset browser selected: %s", selectedAsset.c_str());
        }
    }
    if (!graphicsConfigPath.empty() &&
        !ets1::saveGraphicsSettings(graphicsConfigPath, graphicsSettings)) {
        LOGE("Failed to save graphics settings");
    }
    return 1;
}

static bool initEgl(ANativeWindow* window) {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) return false;
    const EGLint attrs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_DEPTH_SIZE, 16,
        EGL_NONE
    };
    EGLConfig config{};
    EGLint count = 0;
    if (!eglChooseConfig(display, attrs, &config, 1, &count) || count == 0) return false;
    EGLint format = 0;
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);
    ANativeWindow_setBuffersGeometry(window, 0, 0, format);
    const EGLint ctxAttrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttrs);
    surface = eglCreateWindowSurface(display, config, window, nullptr);
    if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE) return false;
    return eglMakeCurrent(display, surface, surface, context) == EGL_TRUE;
}

static int appliedVsync = -1;

static void destroyEgl() {
    appliedVsync = -1; // surface baru harus diset ulang
    if (display != EGL_NO_DISPLAY) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
        eglTerminate(display);
    }
    display = EGL_NO_DISPLAY;
    surface = EGL_NO_SURFACE;
    context = EGL_NO_CONTEXT;
}

static std::thread loadThread;
static std::atomic<bool> loadDone{false};
static std::atomic<float> loadProgress{0.1f};
static bool loadStarted = false, uiApplied = false, hasTexture = false, musicStarted = false, musicAttempted = false;
static std::vector<std::string> pendingEntries;
struct PendingLobbyTexture { uint32_t materialIndex = 0; ets1::DecodedTexture decoded; std::vector<uint32_t> aliases; int mode = 0; float tint[3] = {1.f,1.f,1.f}; };
static std::vector<PendingLobbyTexture> pendingLobbyTextures;
static std::vector<GLuint> lobbyTextures;
static ets1::DecodedTexture pendingTexture;
static ets1::StaticMesh pendingLobbyMesh;
static std::vector<ets1::StaticMesh> pendingLobbyWheelMeshes;
struct PendingMusicCandidate {
    std::string path;
    std::string extension;
    std::vector<uint8_t> bytes;
};
static std::vector<PendingMusicCandidate> pendingMusicCandidates;
static std::atomic<bool> musicDataReady{false};
static bool hasLobbyMesh = false;
// Runtime budgets follow guest-visible RAM/GPU capabilities. These values are
// conservative ceilings, not emulator-specific overrides.
static size_t runtimeMusicBudgetBytes = 16u * 1024u * 1024u;
static size_t runtimeTextureBudgetBytes = 8u * 1024u * 1024u;
static size_t runtimeDetachedMeshBudgetBytes = 8u * 1024u * 1024u;
static size_t runtimeMaxMusicCandidates = 2u;

static void configureRuntimeBudgets(const ets1::DeviceCapabilities& device) {
    const int memoryClass = device.memoryClassMb;
    if (memoryClass < 512 || device.softwareRenderer) {
        runtimeMusicBudgetBytes = 8u * 1024u * 1024u;
        // tekstur GPU tidak memakai heap Java, jadi jangan dibatasi terlalu kecil
        runtimeTextureBudgetBytes = (memoryClass >= 192 ? 96u : 48u) * 1024u * 1024u;
        runtimeDetachedMeshBudgetBytes = 24u * 1024u * 1024u;
        runtimeMaxMusicCandidates = 2u;
    } else if (memoryClass < 1024 || device.maxTextureSize < 4096) {
        runtimeMusicBudgetBytes = 16u * 1024u * 1024u;
        runtimeTextureBudgetBytes = 32u * 1024u * 1024u;
        runtimeDetachedMeshBudgetBytes = 16u * 1024u * 1024u;
        runtimeMaxMusicCandidates = 3u;
    } else {
        runtimeMusicBudgetBytes = 32u * 1024u * 1024u;
        runtimeTextureBudgetBytes = 48u * 1024u * 1024u;
        runtimeDetachedMeshBudgetBytes = 32u * 1024u * 1024u;
        runtimeMaxMusicCandidates = 4u;
    }
}

// berjalan di thread terpisah: tidak boleh memanggil OpenGL di sini
static void loadGameData(std::string filesPath) {
        pendingLobbyMesh.clear();
        pendingLobbyWheelMeshes.clear();
        const std::string archivePath = storagePaths.baseArchive.empty()
            ? filesPath + "/Metadata/base.scs"
            : storagePaths.baseArchive;
        loadProgress = 0.4f;
        std::string archiveError;
        if (gameArchive.open(archivePath, &archiveError)) {
            // Load the dedicated UI click sound independently from lobby music.
            std::vector<uint8_t> clickBytes;
            std::string clickError;
            bool clickFound=false;
            for (const auto& entry : gameArchive.entries()) {
                if (normalizedAssetPath(entry.name) == "sound/ui/click.ogg") {
                    clickFound=gameArchive.readFile(entry.name,clickBytes,&clickError);
                    break;
                }
            }
            if (clickFound && !clickBytes.empty()) {
                mkdir((storagePaths.root + "/cache").c_str(),0700);
                std::string clickPrepareError;
                if (ets1::prepareUiClickFromBytes(javaVm,clickBytes,
                        storagePaths.root + "/cache/ets1_ui_click.ogg",
                        graphicsSettings.soundEffectsEnabled,
                        graphicsSettings.effectsVolume * graphicsSettings.masterVolume / 100,
                        &clickPrepareError)) {
                    LOGI("UI click sound loaded from sound/ui/click.ogg");
                    ets1::appendGameLog(storagePaths,"UI click sound loaded: sound/ui/click.ogg");
                } else {
                    LOGE("UI click sound prepare failed: %s",clickPrepareError.c_str());
                    ets1::appendGameLog(storagePaths,"UI click sound error: "+clickPrepareError);
                }
            } else {
                LOGE("sound/ui/click.ogg not found or unreadable: %s",clickError.c_str());
                ets1::appendGameLog(storagePaths,"UI click sound missing: sound/ui/click.ogg");
            }
            // Prefetch the lobby track immediately after mounting the archive so it can
            // start while the loading screen is still visible.
            pendingMusicCandidates.clear();
            // Prefer the conventional main track, then discover other supported music
            // files under music directories because ETS1 packs vary in their basenames.
            // Search the whole archive for playable music. Some ETS1 data packs
            // place menu tracks outside the conventional sound/music directory.
            std::vector<std::pair<int, std::string>> musicCandidates;
            size_t audioFilesSeen = 0;
            for (const auto& entry : gameArchive.entries()) {
                const std::string path = normalizedAssetPath(entry.name);
                const size_t dot = path.find_last_of('.');
                if (dot == std::string::npos) continue;
                const std::string ext = path.substr(dot);
                if (ext != ".ogg" && ext != ".mp3" && ext != ".wav") continue;
                ++audioFilesSeen;
                const size_t slash = path.find_last_of('/');
                const std::string base = path.substr(slash == std::string::npos ? 0 : slash + 1);
                // Lobby music must come from a music directory or an explicitly
                // named main/menu track. Do not feed AI, engine, horn or traffic SFX
                // to MediaPlayer just because they share an audio extension.
                const bool inMusicDirectory =
                    path.find("/music/") != std::string::npos ||
                    path.rfind("music/", 0) == 0;
                const bool namedMenuTrack = base == "main" + ext ||
                    base == "menu" + ext || base == "music" + ext;
                // Some ETS1 revisions store the menu soundtrack outside a
                // directory literally named "music". As a conservative fallback,
                // admit substantial audio files unless their path clearly identifies
                // a vehicle/traffic sound effect.
                const bool likelyEffect =
                    path.find("/engine/") != std::string::npos ||
                    path.find("/horn/") != std::string::npos ||
                    path.find("/traffic/") != std::string::npos ||
                    path.find("/vehicle/") != std::string::npos ||
                    path.find("/truck/") != std::string::npos ||
                    path.find("/gearbox/") != std::string::npos ||
                    path.find("/brake/") != std::string::npos;
                const bool largeFallback = entry.size >= 512u * 1024u && !likelyEffect;
                if (!inMusicDirectory && !namedMenuTrack && !largeFallback) continue;
                int rank = 40;
                if (base == "main" + ext) rank = 0;
                else if (base == "menu" + ext) rank = 5;
                else if (base == "music" + ext) rank = 10;
                else if (inMusicDirectory) rank = 20;
                musicCandidates.emplace_back(rank, entry.name);
            }
            std::stable_sort(musicCandidates.begin(), musicCandidates.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });
            LOGI("Audio discovery: playable candidates=%zu", musicCandidates.size());
            ets1::appendGameLog(storagePaths, "Audio discovery candidates: " +
                std::to_string(musicCandidates.size()) + " (all audio files=" +
                std::to_string(audioFilesSeen) + ")");
            for (size_t i = 0; i < musicCandidates.size(); ++i) {
                const auto& candidate = musicCandidates[i];
                std::string musicError;
                std::vector<uint8_t> candidateBytes;
                if (!gameArchive.readFile(candidate.second, candidateBytes, &musicError) ||
                    candidateBytes.empty()) {
                    LOGE("Audio candidate rejected: %s (%s)", candidate.second.c_str(),
                         musicError.empty() ? "empty file" : musicError.c_str());
                    continue;
                }
                // Ignore tiny non-track sound effects when choosing fallback music.
                if (candidateBytes.size() < 32u * 1024u && candidate.first >= 40) {
                    LOGI("Audio candidate skipped as likely short effect: %s (%zu bytes)",
                         candidate.second.c_str(), candidateBytes.size());
                    continue;
                }
                size_t stagedBytes = 0;
                for (const auto& staged : pendingMusicCandidates) stagedBytes += staged.bytes.size();
                if (pendingMusicCandidates.size() >= runtimeMaxMusicCandidates ||
                    stagedBytes >= runtimeMusicBudgetBytes ||
                    candidateBytes.size() > runtimeMusicBudgetBytes - stagedBytes) {
                    LOGI("Audio candidate staging limit reached; remaining candidates skipped");
                    break;
                }
                PendingMusicCandidate staged;
                staged.path = candidate.second;
                const size_t dot = candidate.second.find_last_of('.');
                staged.extension = dot == std::string::npos ? "" : candidate.second.substr(dot);
                staged.bytes = std::move(candidateBytes);
                LOGI("Staged lobby music candidate: %s (%zu bytes)",
                     staged.path.c_str(), staged.bytes.size());
                ets1::appendGameLog(storagePaths, "Staged lobby music candidate: " + staged.path);
                pendingMusicCandidates.push_back(std::move(staged));
            }
            musicDataReady.store(true,std::memory_order_release);
            loadProgress = 0.6f;
            assetCatalog = ets1::buildAssetCatalog(gameArchive);
            std::vector<std::string> browserEntries;
            browserEntries.reserve(assetCatalog.modelGeometry + assetCatalog.modelDescriptors +
                                   assetCatalog.animations + assetCatalog.textures +
                                   assetCatalog.textureRefs + assetCatalog.materials);
            for (const auto& entry : gameArchive.entries()) {
                const size_t dot = entry.name.find_last_of('.');
                if (dot == std::string::npos) continue;
                std::string extension = entry.name.substr(dot);
                std::transform(extension.begin(), extension.end(), extension.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (extension == ".pmg" || extension == ".pmd" || extension == ".pma" ||
                    extension == ".dds" || extension == ".tobj" || extension == ".mat") {
                    browserEntries.push_back(entry.name);
                }
            }
            pendingEntries = std::move(browserEntries);
            LOGI("Mounted ETS1 archive: %s (%zu entries)", archivePath.c_str(), gameArchive.entryCount());
            ets1::appendGameLog(storagePaths, "Mounted base.scs successfully");
            loadProgress = 0.82f;
            LOGI("Asset catalog: pmg=%zu pmd=%zu pma=%zu pmc=%zu ppd=%zu dds=%zu tobj=%zu mat=%zu sii=%zu ogg=%zu other=%zu",
                 assetCatalog.modelGeometry, assetCatalog.modelDescriptors, assetCatalog.animations,
                 assetCatalog.collisions, assetCatalog.prefabs, assetCatalog.textures,
                 assetCatalog.textureRefs, assetCatalog.materials, assetCatalog.definitions,
                 assetCatalog.audio, assetCatalog.other);
            // Decode one static Prism truck mesh for the lobby showroom.
            std::vector<std::string> truckModels;
            std::vector<std::string> fallbackModels;
            for (const auto& entry : gameArchive.entries()) {
                const std::string normalizedName = normalizedAssetPath(entry.name);
                const size_t dot = normalizedName.find_last_of('.');
                if (dot == std::string::npos || normalizedName.substr(dot) != ".pmg") continue;
                fallbackModels.push_back(entry.name);
                // Hanya folder kendaraan: nama "truck" saja juga cocok dengan bangunan dealer.
                if (normalizedName.find("vehicle/truck/") != std::string::npos &&
                    normalizedName.find("interior") == std::string::npos &&
                    normalizedName.find("wheel") == std::string::npos)
                    truckModels.push_back(entry.name);
            }
            const size_t truckCandidateCount = truckModels.size();
            LOGI("Showroom discovery: PMG candidates=%zu (archive total=%zu)",
                 truckModels.size(), fallbackModels.size());
            ets1::appendGameLog(storagePaths, "Showroom PMG candidates: " +
                std::to_string(truckModels.size()) + " (archive total=" +
                std::to_string(fallbackModels.size()) + ")");
            // Build companion statistics once. The previous comparator rescanned every
            // archive entry for every PMG comparison (O(PMG log PMG * archive)),
            // which could keep 32-bit devices on the loading screen for a very long time.
            struct CompanionStats { int pmd=0, mat=0, tobj=0, dds=0; };
            std::unordered_map<std::string, CompanionStats> companionsByDirectory;
            std::unordered_map<std::string, int> exactPmdByStem;
            companionsByDirectory.reserve(gameArchive.entryCount()/4 + 1);
            exactPmdByStem.reserve(gameArchive.entryCount()/8 + 1);
            for (const auto& entry : gameArchive.entries()) {
                const std::string normalized = normalizedAssetPath(entry.name);
                const size_t dot = normalized.find_last_of('.');
                if (dot == std::string::npos) continue;
                const size_t slash = normalized.find_last_of('/');
                const std::string dir = slash == std::string::npos ? std::string() : normalized.substr(0, slash+1);
                const std::string ext = normalized.substr(dot);
                auto& stats = companionsByDirectory[dir];
                if (ext == ".pmd") { ++stats.pmd; ++exactPmdByStem[normalized.substr(0,dot)]; }
                else if (ext == ".mat") ++stats.mat;
                else if (ext == ".tobj") ++stats.tobj;
                else if (ext == ".dds") ++stats.dds;
            }
            // Rank the likely truck body first using O(1) lookups per comparison.
            std::sort(truckModels.begin(), truckModels.end(), [&](const std::string& a, const std::string& b) {
                const auto score = [&](const std::string& path) {
                    const std::string normalized = normalizedAssetPath(path);
                    const size_t slash = normalized.find_last_of('/');
                    const std::string dir = slash == std::string::npos ? std::string() : normalized.substr(0,slash+1);
                    const size_t dot = normalized.find_last_of('.');
                    const std::string stem = dot == std::string::npos ? normalized : normalized.substr(0,dot);
                    const auto found = companionsByDirectory.find(dir);
                    const CompanionStats stats = found == companionsByDirectory.end() ? CompanionStats{} : found->second;
                    int value = normalized.find("model.pmg") != std::string::npos ? 100 : 0;
                    const auto exact = exactPmdByStem.find(stem);
                    if (exact != exactPmdByStem.end()) value += 1000;
                    value += std::min(stats.pmd,8)*40 + std::min(stats.mat,16)*8 +
                             std::min(stats.tobj,16)*4 + std::min(stats.dds,32);
                    if (normalized.find("interior") != std::string::npos) value -= 300;
                    if (normalized.find("wheel") != std::string::npos) value -= 200;
                    return value;
                };
                const int sa = score(a), sb = score(b);
                return sa == sb ? a.size() < b.size() : sa > sb;
            });
            std::string lobbyModelPath;
            std::string lobbyModelFailure = truckModels.empty()
                ? "NO TRUCK PMG FOUND IN BASE.SCS" : "NO COMPATIBLE STATIC PMG FORMAT";
            size_t pmgAttempted = 0;
            size_t pmgRejected = 0;
            std::vector<std::string> pmgFailureSamples;
            // Probe likely truck PMGs first and keep the largest valid body candidate.
            // Only if none decode do we inspect non-truck PMGs as a compatibility fallback.
            uint64_t bestMeshScore = 0;
            constexpr size_t kMaxShowroomPmgProbes = 96;
            const auto probeModels = [&](const std::vector<std::string>& models,
                                         const char* category) {
                size_t probed = 0;
                for (const auto& path : models) {
                    if (probed >= kMaxShowroomPmgProbes) break;
                    ++probed;
                    std::string modelError;
                    ets1::StaticMesh candidateMesh;
                    ++pmgAttempted;
                    if (ets1::loadPmgStaticMesh(gameArchive,path,candidateMesh,&modelError)) {
                        const uint64_t vertices = candidateMesh.positions.size() / 3;
                        const uint64_t triangles = candidateMesh.indices.size() / 3;
                        uint64_t score = triangles * 4u + vertices;
                        const std::string normalized = normalizedAssetPath(path);
                        if (normalized.find("wheel") != std::string::npos ||
                            normalized.find("tyre") != std::string::npos ||
                            normalized.find("tire") != std::string::npos ||
                            normalized.find("rim") != std::string::npos ||
                            normalized.find("mirror") != std::string::npos ||
                            normalized.find("interior") != std::string::npos) score /= 4u;
                        LOGI("Showroom %s PMG: %s vertices=%llu triangles=%llu score=%llu",
                             category,path.c_str(),static_cast<unsigned long long>(vertices),
                             static_cast<unsigned long long>(triangles),
                             static_cast<unsigned long long>(score));
                        if (!hasLobbyMesh || score > bestMeshScore) {
                            pendingLobbyMesh = std::move(candidateMesh);
                            bestMeshScore = score;
                            hasLobbyMesh = true;
                            lobbyModelPath = path;
                        }
                    } else {
                        ++pmgRejected;
                        if (pmgFailureSamples.size() < 24)
                            pmgFailureSamples.push_back(path + " (" + modelError + ")");
                        LOGI("Lobby PMG skipped %s: %s",path.c_str(),modelError.c_str());
                    }
                }
            };
            std::vector<std::string> truckOnlyModels(truckModels.begin(),
                truckModels.begin() + static_cast<std::ptrdiff_t>(truckCandidateCount));
            // Truk acak tiap aplikasi dibuka: pilih dari semua .../<merk>/truck.pmg
            std::vector<std::string> bodies;
            for (const auto& path : truckOnlyModels) {
                const std::string n = normalizedAssetPath(path);
                if (n.size() >= 10 && n.compare(n.size()-10, 10, "/truck.pmg") == 0) bodies.push_back(path);
            }
            std::mt19937 rng(static_cast<uint32_t>(
                std::chrono::system_clock::now().time_since_epoch().count()) ^ std::random_device{}());
            std::shuffle(bodies.begin(), bodies.end(), rng);
            for (const auto& path : bodies) {
                probeModels({path},"truck");
                if (hasLobbyMesh) break; // kalau gagal decode, coba truk berikutnya
            }
            if (!hasLobbyMesh) probeModels(truckOnlyModels,"truck");
            if (!hasLobbyMesh) {
                LOGE("No truck PMG decoded; trying bounded non-truck PMG fallback");
                (void)fallbackModels; // sengaja tidak memuat bangunan
            }
            if (hasLobbyMesh) {
                LOGI("Lobby PMG selected: %s format=0x%08X vertices=%zu indices=%zu sections=%zu parts=%zu locators=%zu bones=%zu",
                     lobbyModelPath.c_str(),pendingLobbyMesh.formatVersion,pendingLobbyMesh.positions.size()/3,
                     pendingLobbyMesh.indices.size(),pendingLobbyMesh.sections.size(),pendingLobbyMesh.parts.size(),
                     pendingLobbyMesh.locators.size(),pendingLobbyMesh.bones.size());
                ets1::appendGameLog(storagePaths,"Lobby PMG selected: "+lobbyModelPath+
                    " format="+std::to_string(pendingLobbyMesh.formatVersion)+
                    " vertices="+std::to_string(pendingLobbyMesh.positions.size()/3)+
                    " indices="+std::to_string(pendingLobbyMesh.indices.size())+
                    " parts="+std::to_string(pendingLobbyMesh.parts.size())+
                    " locators="+std::to_string(pendingLobbyMesh.locators.size())+
                    " bones="+std::to_string(pendingLobbyMesh.bones.size()));
                for(size_t partIndex=0;partIndex<pendingLobbyMesh.parts.size()&&partIndex<32u;++partIndex){
                    const auto& part=pendingLobbyMesh.parts[partIndex];
                    LOGI("Lobby PMG part[%zu]: %s pieces=%u+%u locators=%u+%u",
                         partIndex,part.name.c_str(),part.firstPiece,part.pieceCount,part.firstLocator,part.locatorCount);
                }
                lobbyModelFailure.clear();
            }
            LOGI("Showroom PMG parse summary: attempted=%zu rejected=%zu decoded=%s",
                 pmgAttempted, pmgRejected, hasLobbyMesh ? "yes" : "no");
            ets1::appendGameLog(storagePaths, "Showroom PMG parse summary: attempted=" +
                std::to_string(pmgAttempted) + " rejected=" + std::to_string(pmgRejected) +
                " decoded=" + (hasLobbyMesh ? std::string("yes") : std::string("no")));
            for (const auto& sample : pmgFailureSamples) {
                LOGI("PMG failure sample: %s", sample.c_str());
                ets1::appendGameLog(storagePaths, "PMG failure sample: " + sample);
            }
            // Merge sibling PMGs that share the selected model's directory and basename
            // prefix (for example body/chassis/cab pieces). Avoid pulling in unrelated
            // truck variants from the same archive directory.
            struct ShowroomComponentModel { std::string path; uint32_t pieceBase=0; uint32_t materialBase=0; std::string variantName; };
            std::vector<ShowroomComponentModel> showroomComponentModels;
            if (hasLobbyMesh) {
                showroomComponentModels.push_back({lobbyModelPath, 0, 0, {}});
                const std::string selectedNormalized = normalizedAssetPath(lobbyModelPath);
                const size_t selectedSlash = selectedNormalized.find_last_of('/');
                const size_t selectedDot = selectedNormalized.find_last_of('.');
                const std::string selectedDir = selectedSlash == std::string::npos
                    ? std::string() : selectedNormalized.substr(0, selectedSlash + 1);
                const size_t selectedBase = selectedSlash == std::string::npos ? 0 : selectedSlash + 1;
                const std::string selectedStem = selectedNormalized.substr(
                    selectedBase, (selectedDot == std::string::npos ? selectedNormalized.size() : selectedDot) - selectedBase);
                size_t mergedComponents = 1;
                for (const auto& entry : gameArchive.entries()) {
                    if (mergedComponents >= 24) break;
                    const std::string candidate = normalizedAssetPath(entry.name);
                    const size_t slash = candidate.find_last_of('/');
                    const size_t dot = candidate.find_last_of('.');
                    if (dot == std::string::npos || candidate.substr(dot) != ".pmg") continue;
                    const std::string dir = slash == std::string::npos
                        ? std::string() : candidate.substr(0, slash + 1);
                    const size_t base = slash == std::string::npos ? 0 : slash + 1;
                    const std::string stem = candidate.substr(base, dot - base);
                    if (dir != selectedDir || stem.size() <= selectedStem.size() ||
                        stem.compare(0, selectedStem.size(), selectedStem) != 0 ||
                        stem[selectedStem.size()] != '_') continue;
                    ets1::StaticMesh component;
                    std::string componentError;
                    if (!ets1::loadPmgStaticMesh(gameArchive, entry.name, component, &componentError)) {
                        LOGI("Showroom sibling PMG skipped %s: %s", entry.name.c_str(), componentError.c_str());
                        continue;
                    }
                    // The showroom renderer currently uploads 16-bit element indices.
                    // Never let an optional cab/chassis/accessory push the valid body
                    // beyond that limit and cause the entire truck to be rejected.
                    const size_t currentVertices = pendingLobbyMesh.positions.size() / 3u;
                    const size_t componentVertices = component.positions.size() / 3u;
                    if (currentVertices > 65535u ||
                        componentVertices > 65535u - currentVertices) {
                        LOGI("Showroom sibling PMG skipped (16-bit vertex budget): %s current=%zu add=%zu",
                             entry.name.c_str(), currentVertices, componentVertices);
                        continue;
                    }
                    uint32_t componentPieceBase = 0;
                    uint32_t componentMaterialBase = 0;
                    for (const auto& section : pendingLobbyMesh.sections) {
                        componentPieceBase = std::max(componentPieceBase, section.pieceIndex + 1);
                        componentMaterialBase = std::max(componentMaterialBase, section.materialIndex + 1);
                    }
                    if (!ets1::appendStaticMesh(pendingLobbyMesh, component, &componentError)) {
                        LOGI("Showroom sibling PMG not merged %s: %s", entry.name.c_str(), componentError.c_str());
                        continue;
                    }
                    showroomComponentModels.push_back({entry.name, componentPieceBase, componentMaterialBase, {}});
                    ++mergedComponents;
                    LOGI("Showroom sibling PMG merged: %s vertices=%zu indices=%zu",
                         entry.name.c_str(), component.positions.size() / 3, component.indices.size());
                    ets1::appendGameLog(storagePaths, "Showroom component merged: " + entry.name);
                }
                // Wheel meshes are frequently stored as separate PMGs rather than
                // basename-prefixed siblings. Discover them in the selected truck's
                // own directory tree and merge them as independent pieces so the
                // showroom does not render a cab/body with missing wheels.
                std::unordered_set<std::string> mergedPaths;
                for (const auto& item : showroomComponentModels)
                    mergedPaths.insert(normalizedAssetPath(item.path));
                const bool hasRootWheelLocators=std::any_of(pendingLobbyMesh.locators.begin(),pendingLobbyMesh.locators.end(),
                    [](const ets1::StaticMeshLocator& locator){
                        return locator.componentPieceBase==0&&
                            (locator.name.rfind("wheel_f_",0)==0||locator.name.rfind("wheel_r_",0)==0);
                    });
                size_t wheelAnchorCount=0;
                for(const auto& locator:pendingLobbyMesh.locators){
                    if((!hasRootWheelLocators||locator.componentPieceBase==0)&&
                       (locator.name.rfind("wheel_f_",0)==0||locator.name.rfind("wheel_r_",0)==0)){
                        ++wheelAnchorCount;
                        LOGI("Showroom wheel locator: %s pos=(%.3f,%.3f,%.3f) quat(wxyz)=(%.3f,%.3f,%.3f,%.3f)",
                             locator.name.c_str(),locator.position[0],locator.position[1],locator.position[2],
                             locator.rotation[0],locator.rotation[1],locator.rotation[2],locator.rotation[3]);
                        ets1::appendGameLog(storagePaths,"Wheel locator: "+locator.name+
                            " pos=("+std::to_string(locator.position[0])+","+std::to_string(locator.position[1])+","+std::to_string(locator.position[2])+") rot=("+
                            std::to_string(locator.rotation[0])+","+std::to_string(locator.rotation[1])+","+
                            std::to_string(locator.rotation[2])+","+std::to_string(locator.rotation[3])+")");
                    }
                }
                LOGI("Showroom wheel anchors decoded: %zu",wheelAnchorCount);
                auto addDetachedWheel=[&](ets1::StaticMesh instance,const std::string& assetName,const std::string& variantName)->bool{
                    if(pendingLobbyWheelMeshes.size()>=16u||mergedComponents>=24u){LOGI("Showroom detached wheel instance/component limit reached");return false;}
                    size_t detachedBytes=0;
                    for(const auto& previous:pendingLobbyWheelMeshes)
                        detachedBytes+=previous.positions.size()*sizeof(float)+previous.normals.size()*sizeof(float)+
                            previous.texcoords.size()*sizeof(float)+previous.indices.size()*sizeof(uint16_t);
                    const size_t bytes=instance.positions.size()*sizeof(float)+instance.normals.size()*sizeof(float)+
                        instance.texcoords.size()*sizeof(float)+instance.indices.size()*sizeof(uint16_t);
                    if(detachedBytes>=runtimeDetachedMeshBudgetBytes||bytes>runtimeDetachedMeshBudgetBytes-detachedBytes){
                        LOGI("Showroom detached mesh memory budget reached; skipping %s (%zu bytes)",assetName.c_str(),bytes);
                        return false;
                    }
                    uint32_t pieceBase=0;
                    uint32_t materialBase=0;
                    for(const auto& section:pendingLobbyMesh.sections){
                        pieceBase=std::max(pieceBase,section.pieceIndex+1);
                        materialBase=std::max(materialBase,section.materialIndex+1);
                    }
                    for(const auto& previous:pendingLobbyWheelMeshes)for(const auto& section:previous.sections){
                        pieceBase=std::max(pieceBase,section.pieceIndex+1);
                        materialBase=std::max(materialBase,section.materialIndex+1);
                    }
                    // Locator roda berotasi +-90 derajat pada sumbu Y, sedangkan mesh roda
                    // (varian left/right) sudah menghadap sisinya sendiri. Rotasinya
                    // dibuang, hanya skala dan posisi locator yang dipakai.
                    if(!variantName.empty()){
                        auto& t=instance.transform;
                        const float s=std::sqrt(t[0]*t[0]+t[1]*t[1]+t[2]*t[2]);
                        for(int k : {1,2,4,6,8,9}) t[k]=0.f;
                        t[0]=t[5]=t[10]=s;
                    }
                    for(auto& section:instance.sections){section.pieceIndex+=pieceBase;section.materialIndex+=materialBase;}
                    for(auto& part:instance.parts){part.firstPiece+=pieceBase;part.componentPieceBase=pieceBase;}
                    for(auto& locator:instance.locators)locator.componentPieceBase=pieceBase;
                    const size_t vertices=instance.positions.size()/3u,indices=instance.indices.size();
                    pendingLobbyWheelMeshes.push_back(std::move(instance));
                    showroomComponentModels.push_back({assetName,pieceBase,materialBase,variantName});
                    ++mergedComponents;
                    LOGI("Showroom detached wheel instance: %s vertices=%zu indices=%zu pieceBase=%u",
                         assetName.c_str(),vertices,indices,pieceBase);
                    ets1::appendGameLog(storagePaths,"Showroom detached wheel instance: "+assetName+
                        " pieceBase="+std::to_string(pieceBase));
                    return true;
                };
                // Keep body-space bounds for diagnostics. A standalone wheel PMG can
                // contain valid triangles yet still require a PMG locator transform before
                // it belongs on the truck; logging both spaces makes that mismatch visible.
                float bodyMin[3] = {std::numeric_limits<float>::max(),
                                    std::numeric_limits<float>::max(),
                                    std::numeric_limits<float>::max()};
                float bodyMax[3] = {-std::numeric_limits<float>::max(),
                                    -std::numeric_limits<float>::max(),
                                    -std::numeric_limits<float>::max()};
                for (size_t vertex = 0; vertex + 2 < pendingLobbyMesh.positions.size(); vertex += 3) {
                    for (size_t axis = 0; axis < 3; ++axis) {
                        const float value = pendingLobbyMesh.positions[vertex + axis];
                        bodyMin[axis] = std::min(bodyMin[axis], value);
                        bodyMax[axis] = std::max(bodyMax[axis], value);
                    }
                }
                for (const auto& entry : gameArchive.entries()) {
                    if (mergedComponents >= 24) break;
                    const std::string candidate = normalizedAssetPath(entry.name);
                    const size_t dot = candidate.find_last_of('.');
                    if (dot == std::string::npos || candidate.substr(dot) != ".pmg") continue;
                    // A root-level selected PMG has no reliable truck scope. Do not
                    // accidentally pull wheel meshes from every vehicle in base.scs.
                    if (selectedDir.empty() || candidate.size() <= selectedDir.size() ||
                        candidate.compare(0, selectedDir.size(), selectedDir) != 0) continue;
                    const std::string fileName = candidate.substr(candidate.find_last_of('/') == std::string::npos
                        ? 0 : candidate.find_last_of('/') + 1);
                    if (fileName.find("wheel") == std::string::npos &&
                        fileName.find("tyre") == std::string::npos &&
                        fileName.find("tire") == std::string::npos &&
                        fileName.find("rim") == std::string::npos) continue;
                    // Steering-wheel and spare-wheel assets are not road-wheel
                    // assemblies; those are either part of the cab or separate options.
                    if (fileName.find("steer") != std::string::npos ||
                        fileName.find("spare") != std::string::npos) continue;
                    if (!mergedPaths.insert(candidate).second) continue;
                    ets1::StaticMesh wheelMesh;
                    std::string wheelError;
                    if (!ets1::loadPmgStaticMesh(gameArchive, entry.name, wheelMesh, &wheelError)) {
                        LOGI("Showroom wheel PMG skipped %s: %s", entry.name.c_str(), wheelError.c_str());
                        continue;
                    }
                    float wheelMin[3] = {std::numeric_limits<float>::max(),
                                         std::numeric_limits<float>::max(),
                                         std::numeric_limits<float>::max()};
                    float wheelMax[3] = {-std::numeric_limits<float>::max(),
                                         -std::numeric_limits<float>::max(),
                                         -std::numeric_limits<float>::max()};
                    for (size_t vertex = 0; vertex + 2 < wheelMesh.positions.size(); vertex += 3) {
                        for (size_t axis = 0; axis < 3; ++axis) {
                            const float value = wheelMesh.positions[vertex + axis];
                            wheelMin[axis] = std::min(wheelMin[axis], value);
                            wheelMax[axis] = std::max(wheelMax[axis], value);
                        }
                    }
                    LOGI("Showroom wheel PMG bounds %s: min=(%.3f,%.3f,%.3f) max=(%.3f,%.3f,%.3f) bodyMin=(%.3f,%.3f,%.3f) bodyMax=(%.3f,%.3f,%.3f)",
                         entry.name.c_str(),
                         wheelMin[0], wheelMin[1], wheelMin[2], wheelMax[0], wheelMax[1], wheelMax[2],
                         bodyMin[0], bodyMin[1], bodyMin[2], bodyMax[0], bodyMax[1], bodyMax[2]);
                    ets1::appendGameLog(storagePaths, "Wheel PMG bounds: " + entry.name +
                        " min=(" + std::to_string(wheelMin[0]) + "," + std::to_string(wheelMin[1]) + "," + std::to_string(wheelMin[2]) +
                        ") max=(" + std::to_string(wheelMax[0]) + "," + std::to_string(wheelMax[1]) + "," + std::to_string(wheelMax[2]) + ")");
                    const bool assetFront=fileName.find("front")!=std::string::npos;
                    const bool assetRear=fileName.find("rear")!=std::string::npos;
                    std::vector<const ets1::StaticMeshLocator*> anchors;
                    for(const auto& locator:pendingLobbyMesh.locators){
                        const bool front=locator.name.rfind("wheel_f_",0)==0;
                        const bool rear=locator.name.rfind("wheel_r_",0)==0;
                        if((hasRootWheelLocators&&locator.componentPieceBase!=0)||(!front&&!rear))continue;
                        if(assetFront&&!front)continue;
                        if(assetRear&&!rear)continue;
                        anchors.push_back(&locator);
                    }
                    if(anchors.empty()){
                        addDetachedWheel(std::move(wheelMesh),entry.name,{});
                    }else{
                        // The PMG "l"/"r" part names can describe the two surface
                        // groups of one wheel assembly, not separate vehicle-side wheels.
                        // Preserve the complete wheel and mount one instance per truck locator.
                        for(const auto* anchor:anchors){
                            ets1::StaticMesh instance=wheelMesh;
                            ets1::setMeshTransformFromLocator(instance,*anchor);
                            if(!addDetachedWheel(std::move(instance),entry.name,anchor->position[0]<0.f?"left":"right"))break;
                        }
                    }
                }
                // Older truck packages keep the road-wheel model in the shared
                // vehicle/wheel tree rather than beside the truck descriptor.
                if(pendingLobbyWheelMeshes.empty()&&wheelAnchorCount>0){
                    bool genericFrontLoaded=false,genericRearLoaded=false;
                    std::vector<const ets1::ScsArchive::Entry*> sharedWheelCandidates;
                    for(const auto& entry:gameArchive.entries()){
                        const std::string candidate=normalizedAssetPath(entry.name);
                        const size_t dot=candidate.find_last_of('.');
                        if(dot==std::string::npos||candidate.substr(dot)!=".pmg"||
                           candidate.find("vehicle/wheel/")==std::string::npos)continue;
                        const size_t slash=candidate.find_last_of('/');
                        const std::string fileName=candidate.substr(slash==std::string::npos?0:slash+1,dot-(slash==std::string::npos?0:slash+1));
                        if((fileName.find("front")==std::string::npos&&fileName.find("rear")==std::string::npos)||
                           fileName.find("spare")!=std::string::npos)continue;
                        sharedWheelCandidates.push_back(&entry);
                    }
                    // Archive directory order is not a model-selection policy.
                    // Prefer canonical front.pmg/rear.pmg; rear_single is only a fallback.
                    auto wheelCandidateRank=[](const ets1::ScsArchive::Entry* entry){
                        const std::string candidate=normalizedAssetPath(entry->name);
                        const size_t slash=candidate.find_last_of('/');
                        const std::string fileName=candidate.substr(slash==std::string::npos?0:slash+1);
                        if(fileName=="front.pmg"||fileName=="rear.pmg")return 0;
                        if(fileName.find("rear_single")!=std::string::npos)return 2;
                        return 1;
                    };
                    std::sort(sharedWheelCandidates.begin(),sharedWheelCandidates.end(),
                        [&](const auto* a,const auto* b){
                            const int rankA=wheelCandidateRank(a),rankB=wheelCandidateRank(b);
                            if(rankA!=rankB)return rankA<rankB;
                            return normalizedAssetPath(a->name)<normalizedAssetPath(b->name);
                        });
                    for(const auto* entry:sharedWheelCandidates){
                        if(genericFrontLoaded&&genericRearLoaded)break;
                        const std::string candidate=normalizedAssetPath(entry->name);
                        const size_t dot=candidate.find_last_of('.');
                        const size_t slash=candidate.find_last_of('/');
                        const std::string fileName=candidate.substr(slash==std::string::npos?0:slash+1,dot-(slash==std::string::npos?0:slash+1));
                        const bool front=fileName.find("front")!=std::string::npos;
                        const bool rear=fileName.find("rear")!=std::string::npos;
                        if((front&&genericFrontLoaded)||(rear&&genericRearLoaded))continue;
                        ets1::StaticMesh sharedWheel;std::string sharedError;
                        if(!ets1::loadPmgStaticMesh(gameArchive,entry->name,sharedWheel,&sharedError)){
                            LOGI("Shared wheel PMG skipped %s: %s",entry->name.c_str(),sharedError.c_str());continue;
                        }
                        bool addedForAxle=false;
                        for(const auto& locator:pendingLobbyMesh.locators){
                            const bool isFront=locator.name.rfind("wheel_f_",0)==0;
                            const bool isRear=locator.name.rfind("wheel_r_",0)==0;
                            if((hasRootWheelLocators&&locator.componentPieceBase!=0)||(front&&!isFront)||(rear&&!isRear)||(!isFront&&!isRear))continue;
                            // Keep both "l" and "r" PMG surface groups together.
                            ets1::StaticMesh instance=sharedWheel;
                            ets1::setMeshTransformFromLocator(instance,locator);
                            if(!addDetachedWheel(std::move(instance),entry->name,locator.position[0]<0.f?"left":"right"))break;
                            addedForAxle=true;
                        }
                        if(front&&addedForAxle){
                            genericFrontLoaded=true;
                            LOGI("Selected shared front wheel model: %s",entry->name.c_str());
                        }
                        if(rear&&addedForAxle){
                            genericRearLoaded=true;
                            LOGI("Selected shared rear wheel model: %s",entry->name.c_str());
                        }
                    }
                }
                // Interior (jok, dasbor) dimuat setelah roda. Hanya dipasang kalau
                // posisinya memang di dalam bodi, supaya tidak ada benda melayang.
                for (auto& piece : ets1::loadTruckInterior(gameArchive, lobbyModelPath)) {
                    // Interior disimpan relatif terhadap locator "driver" di truck.pmg.
                    // Spion interior punya titik sendiri, jadi dilewati dulu.
                    if (piece.path.find("mirror") != std::string::npos) continue;
                    for (const auto& locator : pendingLobbyMesh.locators) {
                        if (locator.name != "driver") continue;
                        for (size_t v = 0; v + 2 < piece.mesh.positions.size(); v += 3)
                            for (size_t axis = 0; axis < 3; ++axis)
                                // kepala sopir ada di atas locator (diukur dari spion Scania)
                                piece.mesh.positions[v + axis] += locator.position[axis] +
                                    (axis == 1 ? 1.32f : axis == 2 ? 0.34f : 0.f);
                        break;
                    }
                    bool inside = true;
                    for (size_t v = 0; v + 2 < piece.mesh.positions.size() && inside; v += 3)
                        for (size_t axis = 0; axis < 3; ++axis) {
                            const float p = piece.mesh.positions[v + axis];
                            if (p < bodyMin[axis] - 0.3f || p > bodyMax[axis] + 0.3f) inside = false;
                        }
                    ets1::appendGameLog(storagePaths, std::string(inside ? "Interior dipasang: "
                        : "Interior dilewati (di luar bodi): ") + piece.path);
                    if (inside) addDetachedWheel(std::move(piece.mesh), piece.path, {});
                }
                LOGI("Showroom component candidate count (including detached wheels): %zu", mergedComponents);
            }
            // Inventory companions beside the selected truck model using normalized
            // archive paths; PMD/PMG parsing below validates their binary tables.
            if (hasLobbyMesh) {
                const size_t slash=lobbyModelPath.find_last_of("/\\\\");
                const std::string modelDir=slash==std::string::npos?std::string():normalizedAssetPath(lobbyModelPath.substr(0,slash+1))+"/";
                const size_t dot=lobbyModelPath.find_last_of('.');
                std::string modelStem=dot==std::string::npos?lobbyModelPath:lobbyModelPath.substr(0,dot);
                std::transform(modelStem.begin(),modelStem.end(),modelStem.begin(),
                    [](unsigned char c){return static_cast<char>(std::tolower(c));});
                size_t companionCount=0, exactStemCount=0;
                for (const auto& entry:gameArchive.entries()) {
                    const std::string normalizedEntry=normalizedAssetPath(entry.name);
                    if (normalizedEntry.size()<=modelDir.size() ||
                        normalizedEntry.compare(0,modelDir.size(),modelDir)!=0) continue;
                    const size_t entryDot=entry.name.find_last_of('.');
                    if (entryDot==std::string::npos) continue;
                    std::string ext=entry.name.substr(entryDot);
                    std::transform(ext.begin(),ext.end(),ext.begin(),
                        [](unsigned char c){return static_cast<char>(std::tolower(c));});
                    if(ext!=".pmd"&&ext!=".mat"&&ext!=".tobj"&&ext!=".dds") continue;
                    std::string stem=normalizedAssetPath(entry.name.substr(0,entryDot));
                    const bool exact=stem==modelStem;
                    if(exact) ++exactStemCount;
                    if(companionCount<32) {
                        LOGI("Truck companion %s%s",entry.name.c_str(),exact?" [same stem]":"");
                        ++companionCount;
                    }
                }
                LOGI("Truck companion inventory: model=%s exact-stem=%zu nearby-assets=%zu",
                     lobbyModelPath.c_str(),exactStemCount,companionCount);
                ets1::appendGameLog(storagePaths,"Truck companion inventory completed for "+lobbyModelPath);

                // Resolve PMD look slots to MAT -> TOBJ -> DDS and bind each texture
                // by the material index stored in its PMG piece descriptor.
                pendingLobbyTextures.clear();
                size_t decodedTextureBytes = 0;
                constexpr size_t kMaxShowroomMaterials = 128;
                struct PmdCandidate { std::string path; uint32_t pieceBase=0; uint32_t materialBase=0; std::string variantName; };
                std::vector<PmdCandidate> pmdCandidates;
                auto pathStem = [](const std::string& path) {
                    const size_t d = path.find_last_of('.');
                    return normalizedAssetPath(d == std::string::npos ? path : path.substr(0, d));
                };
                auto resolveAssetPath = [](const std::string& ownerPath,const std::string& referencePath) {
                    if(referencePath.empty()||referencePath[0]=='/'||referencePath[0]=='\\')return referencePath;
                    const size_t slash=ownerPath.find_last_of("/\\");
                    return slash==std::string::npos?referencePath:ownerPath.substr(0,slash+1)+referencePath;
                };
                for (const auto& componentModel : showroomComponentModels) {
                    const std::string wantedStem = pathStem(componentModel.path);
                    for (const auto& entry : gameArchive.entries()) {
                        if (pathStem(entry.name) != wantedStem) continue;
                        const size_t extPos = entry.name.find_last_of('.');
                        if (extPos == std::string::npos) continue;
                        std::string ext = entry.name.substr(extPos);
                        std::transform(ext.begin(), ext.end(), ext.begin(),
                            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                        if (ext == ".pmd") pmdCandidates.push_back({entry.name, componentModel.pieceBase, componentModel.materialBase, componentModel.variantName});
                    }
                }
                bool resolvedAnyMaterial = false;
                // Roda kiri/kanan/belakang memakai DDS yang sama: decode sekali saja
                // supaya budget tekstur tidak habis.
                std::unordered_map<std::string, size_t> textureByDds;
                std::vector<uint32_t> visibilityAppliedComponents;
                for (const auto& pmdCandidate : pmdCandidates) {
                    const std::string& pmdPath = pmdCandidate.path;
                    const uint32_t componentPieceBase = pmdCandidate.pieceBase;
                    const uint32_t componentMaterialBase = pmdCandidate.materialBase;
                    std::vector<uint8_t> pmdBytes;
                    ets1::PmdMaterialReferences refs;
                    std::string resolveError;
                    if (!gameArchive.readFile(pmdPath, pmdBytes, &resolveError)) {
                        LOGI("Showroom PMD read failed %s: %s", pmdPath.c_str(), resolveError.c_str());
                        continue;
                    }
                    // Keep a bounded binary signature sample for diagnosing archive
                    // revisions; PMD v4 tables are decoded with checked section bounds.
                    char pmdHeaderHex[3 * 48 + 1] = {};
                    size_t headerPos = 0;
                    const size_t headerBytes = std::min<size_t>(48, pmdBytes.size());
                    for (size_t byte = 0; byte < headerBytes && headerPos + 3 < sizeof(pmdHeaderHex); ++byte) {
                        const int written = std::snprintf(pmdHeaderHex + headerPos,
                            sizeof(pmdHeaderHex) - headerPos, "%02X ", pmdBytes[byte]);
                        if (written <= 0) break;
                        headerPos += static_cast<size_t>(written);
                    }
                    const uint32_t pmdVersion = pmdBytes.size() >= 4
                        ? (uint32_t(pmdBytes[0]) | (uint32_t(pmdBytes[1]) << 8) |
                           (uint32_t(pmdBytes[2]) << 16) | (uint32_t(pmdBytes[3]) << 24)) : 0u;
                    LOGI("PMD binary probe: path=%s size=%zu version=0x%08X prefix=%s",
                         pmdPath.c_str(), pmdBytes.size(), pmdVersion, pmdHeaderHex);
                    ets1::appendGameLog(storagePaths, "PMD probe: " + pmdPath +
                        " size=" + std::to_string(pmdBytes.size()) +
                        " version=" + std::to_string(pmdVersion) + " prefix=" + pmdHeaderHex);
                    if (!ets1::parsePmdMaterialReferences(pmdBytes, refs, &resolveError)) {
                        LOGI("Showroom PMD material scan skipped %s: %s", pmdPath.c_str(), resolveError.c_str());
                        continue;
                    }
                    size_t selectedVariantIndex=0;
                     if(!pmdCandidate.variantName.empty()){
                         const auto selected=std::find_if(refs.variants.begin(),refs.variants.end(),
                             [&](const ets1::PmdVariant& variant){return variant.name==pmdCandidate.variantName;});
                         if(selected!=refs.variants.end())
                             selectedVariantIndex=static_cast<size_t>(selected-refs.variants.begin());
                         else
                             LOGI("Wheel PMD variant '%s' not found in %s; using first variant",
                                  pmdCandidate.variantName.c_str(),pmdPath.c_str());
                     }
                     const ets1::PmdVariant* selectedVariant=refs.variants.empty()?nullptr:&refs.variants[selectedVariantIndex];
                     if (selectedVariant && !selectedVariant->parts.empty() &&
                        std::find(visibilityAppliedComponents.begin(), visibilityAppliedComponents.end(),
                                  componentPieceBase) == visibilityAppliedComponents.end()) {
                        std::vector<bool> visibility;
                        visibility.reserve(selectedVariant->parts.size());
                        size_t visibleParts=0;
                        for (const auto& part : selectedVariant->parts) {
                            visibility.push_back(part.visible);
                            if(part.visible)++visibleParts;
                        }
                        // Catat part mana yang tampil, untuk cek komponen truk yang hilang.
                        for (const auto& meshPart : pendingLobbyMesh.parts) {
                            if (componentPieceBase != 0 || meshPart.componentPieceBase != 0) continue;
                            const size_t n = static_cast<size_t>(&meshPart - pendingLobbyMesh.parts.data());
                            if (n < visibility.size())
                                ets1::appendGameLog(storagePaths, "PMG part " + meshPart.name +
                                    (visibility[n] ? " : tampil" : " : disembunyikan"));
                        }
                        // Part "shadow" disembunyikan PMD, tapi lobby membutuhkannya.
                        if (componentPieceBase == 0) {
                            size_t n = 0;
                            for (const auto& meshPart : pendingLobbyMesh.parts) {
                                if (meshPart.componentPieceBase != 0) continue;
                                if (meshPart.name == "shadow" && n < visibility.size()) visibility[n] = true;
                                ++n;
                            }
                        }
                        std::string visibilityError;
                        bool foundPartTable=false,appliedVisibility=false;
                        const auto bodyPart=std::find_if(pendingLobbyMesh.parts.begin(),pendingLobbyMesh.parts.end(),
                            [&](const ets1::StaticMeshPart& part){return part.componentPieceBase==componentPieceBase;});
                        if(bodyPart!=pendingLobbyMesh.parts.end()){
                            foundPartTable=true;
                            appliedVisibility=ets1::applyPartVisibility(pendingLobbyMesh,componentPieceBase,visibility,&visibilityError);
                        }else{
                            for(auto& detached:pendingLobbyWheelMeshes){
                                const auto detachedPart=std::find_if(detached.parts.begin(),detached.parts.end(),
                                    [&](const ets1::StaticMeshPart& part){return part.componentPieceBase==componentPieceBase;});
                                if(detachedPart==detached.parts.end())continue;
                                foundPartTable=true;
                                appliedVisibility=ets1::applyPartVisibility(detached,componentPieceBase,visibility,&visibilityError);
                                break;
                            }
                        }
                        if(appliedVisibility){
                            visibilityAppliedComponents.push_back(componentPieceBase);
                            LOGI("Showroom PMD variant applied: %s variant=%s componentPieceBase=%u visible=%zu/%zu",
                                 pmdPath.c_str(),selectedVariant->name.c_str(),componentPieceBase,visibleParts,visibility.size());
                            ets1::appendGameLog(storagePaths,"PMD variant visibility applied: "+pmdPath+
                                " variant="+selectedVariant->name+" visible="+std::to_string(visibleParts)+
                                "/"+std::to_string(visibility.size()));
                        }else{
                            const std::string reason=foundPartTable?visibilityError:"matching PMG part table not present";
                            LOGI("Showroom PMD variant not applied for %s componentPieceBase=%u: %s",
                                 pmdPath.c_str(),componentPieceBase,reason.c_str());
                            ets1::appendGameLog(storagePaths,"PMD variant visibility skipped: "+pmdPath+
                                " reason="+reason);
                        }
                    }
                    const size_t defaultLookCount = refs.materialsByLook.empty()
                        ? refs.materials.size() : refs.materialsByLook.front().size();
                    LOGI("PMD v4 verified tables: looks=%u variants=%u parts=%u materialsPerLook=%u defaultLook=%zu",
                         refs.lookCount, refs.variantCount, refs.partCount, refs.materialsPerLook, defaultLookCount);
                    ets1::appendGameLog(storagePaths, "PMD v4 verified tables: looks=" +
                        std::to_string(refs.lookCount) + " variants=" + std::to_string(refs.variantCount) +
                        " parts=" + std::to_string(refs.partCount) + " materialsPerLook=" +
                        std::to_string(refs.materialsPerLook) + " defaultLook=" + std::to_string(defaultLookCount));
                    // A PMD look is a complete material set. Use look zero (the
                    // descriptor's default look) rather than flattening alternate
                    // paint/material looks into sequential PMG piece slots.
                    const auto& defaultLookMaterials = refs.materialsByLook.empty()
                        ? refs.materials : refs.materialsByLook.front();
                    uint32_t nextMaterialBase = UINT32_MAX;
                    for (const auto& other : pmdCandidates)
                        if (other.materialBase > componentMaterialBase)
                            nextMaterialBase = std::min(nextMaterialBase, other.materialBase);
                    for (size_t materialIndex = 0;
                         componentMaterialBase + materialIndex < nextMaterialBase &&
                         materialIndex < defaultLookMaterials.size() &&
                         pendingLobbyTextures.size() < kMaxShowroomMaterials;
                         ++materialIndex) {
                        const std::string& matReference = defaultLookMaterials[materialIndex];
                        const std::string matPath = resolveAssetPath(pmdPath,matReference);
                        std::vector<uint8_t> matBytes;
                        std::vector<std::string> tobjPaths;
                        if (!gameArchive.readFile(matPath, matBytes, &resolveError) ||
                            !ets1::parseMatTextureReferences(matBytes, tobjPaths, &resolveError)) {
                            LOGI("Showroom MAT unresolved %s: %s", matPath.c_str(), resolveError.c_str());
                            continue;
                        }
                        bool materialResolved = false;
                        for (const auto& tobjReference : tobjPaths) {
                            const std::string tobjPath = resolveAssetPath(matPath,tobjReference);
                            std::vector<uint8_t> tobjBytes;
                            std::string ddsReference;
                            if (!gameArchive.readFile(tobjPath, tobjBytes, &resolveError) ||
                                !ets1::parseTobjTexturePath(tobjBytes, ddsReference, &resolveError)) {
                                LOGI("Showroom TOBJ unresolved %s: %s", tobjPath.c_str(), resolveError.c_str());
                                continue;
                            }
                            const std::string ddsPath = resolveAssetPath(tobjPath,ddsReference);
                            const std::string ddsKey = normalizedAssetPath(ddsPath);
                            const auto cached = textureByDds.find(ddsKey);
                            if (cached != textureByDds.end()) {
                                pendingLobbyTextures[cached->second].aliases.push_back(
                                    componentMaterialBase + static_cast<uint32_t>(materialIndex));
                                materialResolved = true;
                                resolvedAnyMaterial = true;
                                break;
                            }
                            ets1::DecodedTexture decoded;
                            if (!ets1::loadDdsRgba8(gameArchive, ddsPath, decoded, &resolveError)) {
                                LOGI("Showroom DDS unresolved %s: %s", ddsPath.c_str(), resolveError.c_str());
                                ets1::appendGameLog(storagePaths, "DDS gagal: " + ddsPath + " : " + resolveError);
                                if (ddsKey.find("/shadow.dds") == std::string::npos) continue;
                                // bayangan lembut buatan sendiri: pekat di tengah, pudar di tepi
                                constexpr int n = 64;
                                decoded = ets1::DecodedTexture{};
                                decoded.info.width = n; decoded.info.height = n;
                                decoded.rgba.assign(n * n * 4, 0);
                                for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
                                    const float dx = std::fabs((x + .5f) / n * 2.f - 1.f);
                                    const float dy = std::fabs((y + .5f) / n * 2.f - 1.f);
                                    const float k = std::max(0.f, 1.f - dx * dx * dx * dx) * std::max(0.f, 1.f - dy * dy * dy * dy);
                                    decoded.rgba[(y * n + x) * 4 + 3] = static_cast<uint8_t>(k * 220.f);
                                }
                            }
                            if (decoded.rgba.size() > runtimeTextureBudgetBytes -
                                std::min(decodedTextureBytes, runtimeTextureBudgetBytes)) {
                                LOGI("Showroom texture memory budget reached; skipping %s", ddsPath.c_str());
                                break;
                            }
                            decodedTextureBytes += decoded.rgba.size();
                            PendingLobbyTexture pending;
                            pending.materialIndex = componentMaterialBase + static_cast<uint32_t>(materialIndex);
                            pending.decoded = std::move(decoded);
                            if (ddsKey.find("/shadow.dds") != std::string::npos) {
                                pending.mode = 2;
                                auto& px = pending.decoded.rgba;
                                bool hasAlpha = false;
                                for (size_t i = 3; i < px.size(); i += 4) if (px[i] != 255) { hasAlpha = true; break; }
                                if (!hasAlpha) // bayangan berupa gambar abu-abu: gelap = pekat
                                    for (size_t i = 0; i + 3 < px.size(); i += 4) px[i + 3] = static_cast<uint8_t>(255 - px[i]);
                            } else if (ddsKey.find("glass") != std::string::npos) {
                                pending.mode = 1;
                                pending.tint[0] = 0.62f; pending.tint[1] = 0.74f; pending.tint[2] = 0.70f;
                            } else if (ddsKey.find("/interior/") == std::string::npos && ddsKey.size() >= 10 && ddsKey.compare(ddsKey.size()-10, 10, "/color.dds") == 0) {
                                // Warna cat meniru lobby PC (dipilih manual per merk).
                                const auto paint = [&](float r, float g, float b) {
                                    pending.tint[0] = r*1.25f; pending.tint[1] = g*1.25f; pending.tint[2] = b*1.25f;
                                };
                                if (ddsKey.find("scania") != std::string::npos) paint(1.00f,0.56f,0.08f);
                                else if (ddsKey.find("mercedes") != std::string::npos) paint(0.95f,0.93f,0.83f);
                                else if (ddsKey.find("volvo") != std::string::npos) paint(0.78f,0.92f,0.86f);
                                else if (ddsKey.find("renault") != std::string::npos) paint(0.82f,0.08f,0.09f);
                                else paint(0.12f,0.32f,0.72f);
                            }
                            textureByDds[ddsKey] = pendingLobbyTextures.size();
                            pendingLobbyTextures.push_back(std::move(pending));
                            LOGI("Showroom material[%zu] chain: %s -> %s -> %s -> %s",
                                 materialIndex, pmdPath.c_str(), matPath.c_str(),
                                 tobjPath.c_str(), ddsPath.c_str());
                            ets1::appendGameLog(storagePaths,
                                "Showroom material texture resolved: " + ddsPath);
                            materialResolved = true;
                            resolvedAnyMaterial = true;
                            break;
                        }
                        if (!materialResolved)
                            LOGI("No supported base DDS for showroom material %s", matPath.c_str());
                    }
                    // One PMD describes this selected PMG. Only fall through to a
                    // neighbouring PMD when this one produced no usable material.
                    // Budget penuh tidak menghentikan loop: komponen berikutnya
                    // masih bisa memakai tekstur yang sudah ada di cache.
                }
                if (!resolvedAnyMaterial)
                    LOGI("No supported PMD/MAT/TOBJ/DDS material chain for selected showroom mesh");

            }
            if(!hasLobbyMesh) {
                LOGE("Showroom model unavailable: %s (PMG candidates=%zu)", lobbyModelFailure.c_str(), truckModels.size());
                ets1::appendGameLog(storagePaths, "SHOWROOM ERROR: " + lobbyModelFailure +
                    " (PMG candidates=" + std::to_string(truckModels.size()) + ")");
            }
            // Inspect bounded prefixes of model and material companions directly inside base.scs.
            // Prefer the selected truck directory so format discovery follows real Scania assets.
            const size_t selectedSlash=lobbyModelPath.find_last_of("/\\\\");
            const std::string selectedDir=selectedSlash==std::string::npos
                ? std::string() : lobbyModelPath.substr(0,selectedSlash+1);
            size_t modelSamples = 0;
            for (const auto& entry : gameArchive.entries()) {
                if (!selectedDir.empty() &&
                    (entry.name.size()<=selectedDir.size() ||
                     entry.name.compare(0,selectedDir.size(),selectedDir)!=0)) continue;
                const size_t dot = entry.name.find_last_of('.');
                if (dot == std::string::npos) continue;
                std::string extension = entry.name.substr(dot);
                std::transform(extension.begin(), extension.end(), extension.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (extension != ".pmg" && extension != ".pmd" && extension != ".pma" &&
                    extension != ".mat" && extension != ".tobj" && extension != ".dds") continue;
                std::vector<uint8_t> prefix;
                std::string modelError;
                if (!gameArchive.readPrefix(entry.name, 32, prefix, &modelError)) {
                    LOGI("Asset probe skipped %s: %s", entry.name.c_str(), modelError.c_str());
                    continue;
                }
                char hex[32 * 3 + 1] = {};
                size_t pos = 0;
                for (uint8_t byte : prefix) {
                    const int written = std::snprintf(hex + pos, sizeof(hex) - pos,
                                                      "%02X ", static_cast<unsigned int>(byte));
                    if (written <= 0 || static_cast<size_t>(written) >= sizeof(hex) - pos) break;
                    pos += static_cast<size_t>(written);
                }
                LOGI("Truck asset probe %s type=%s size=%u prefix=%s",
                     entry.name.c_str(), extension.c_str(), entry.size, hex);
                ++modelSamples;
                if (modelSamples >= 24) break;
            }
            LOGI("Truck asset header probe inspected %zu entries (max 32 bytes each)", modelSamples);
            // Diagnostic milestone: decode and upload one real DDS from base.scs.
            // The texture is not yet connected to a visible 3D scene.
            size_t ddsCandidatesChecked = 0;
            for (const auto& entry : gameArchive.entries()) {
                const size_t dot = entry.name.find_last_of('.');
                if (dot == std::string::npos) continue;
                std::string extension = entry.name.substr(dot);
                std::transform(extension.begin(), extension.end(), extension.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (extension != ".dds") continue;
                if (++ddsCandidatesChecked > 32) break;
                ets1::DecodedTexture decoded;
                std::string textureError;
                if (ets1::loadDdsRgba8(gameArchive, entry.name, decoded, &textureError)) {
                    pendingTexture = std::move(decoded);
                    hasTexture = true;
                    break;
                }
                LOGI("Skipping unsupported DDS %s: %s", entry.name.c_str(), textureError.c_str());
            }
        } else {
            LOGI("ETS1 data not mounted yet: %s (%s)", archivePath.c_str(), archiveError.c_str());
            ets1::appendGameLog(storagePaths, "WARNING: base.scs not mounted: " + archiveError);
            loadProgress = 0.82f;
            // Release the main-thread audio gate even when base.scs cannot be
            // mounted; otherwise the loading UI waits forever without a useful
            // audio diagnostic and the failure is easy to miss in eurotrucks.log.
            pendingMusicCandidates.clear();
            musicDataReady.store(true, std::memory_order_release);
            LOGE("Audio discovery aborted because base.scs was not mounted: %s",
                 archiveError.c_str());
            ets1::appendGameLog(storagePaths,
                "AUDIO ERROR: discovery aborted because base.scs was not mounted: " + archiveError);
        }
    loadDone = true;
}

// dipanggil di thread utama setiap frame
static void pollLoading() {
    if (uiApplied) return;
    const bool loadingScreenVisible = appWindowStart.time_since_epoch().count() != 0 &&
        std::chrono::duration<float>(std::chrono::steady_clock::now()-appWindowStart).count() >= 2.8f;
    const bool audioReady = musicDataReady.load(std::memory_order_acquire);
    if (!musicAttempted && loadingScreenVisible && audioReady) {
        musicAttempted = true;
        LOGI("Lobby audio start gate reached: candidates=%zu enabled=%s volume=%d vm=%s",
             pendingMusicCandidates.size(), graphicsSettings.musicEnabled ? "yes" : "no",
             graphicsSettings.musicVolume * graphicsSettings.masterVolume / 100,
             javaVm ? "available" : "missing");
        ets1::appendGameLog(storagePaths, "Lobby audio start gate reached: candidates=" +
            std::to_string(pendingMusicCandidates.size()) +
            " enabled=" + (graphicsSettings.musicEnabled ? std::string("yes") : std::string("no")));
        if (!pendingMusicCandidates.empty()) {
            const std::string cacheDir = storagePaths.root + "/cache";
            mkdir(cacheDir.c_str(), 0700);
            bool started = false;
            std::string lastAudioError;
            for (auto& candidate : pendingMusicCandidates) {
                std::string audioError;
                const std::string cacheFile = cacheDir + "/ets1_lobby_music" + candidate.extension;
                LOGI("Trying lobby audio candidate: %s", candidate.path.c_str());
                if (ets1::startMusicFromBytes(javaVm, candidate.bytes, candidate.extension,
                        cacheFile, graphicsSettings.musicEnabled,
                        graphicsSettings.musicVolume * graphicsSettings.masterVolume / 100,
                        &audioError)) {
                    musicStarted = true;
                    started = true;
                    LOGI("Lobby music playback started: %s", candidate.path.c_str());
                    ets1::appendGameLog(storagePaths, "Lobby music playback started: " + candidate.path);
                    break;
                }
                lastAudioError = audioError;
                LOGE("Lobby audio candidate failed: %s (%s)",
                     candidate.path.c_str(), audioError.c_str());
                ets1::appendGameLog(storagePaths,
                    "Audio candidate failed: " + candidate.path + " (" + audioError + ")");
            }
            if (!started) {
                LOGE("All %zu staged lobby audio candidates failed; last error: %s",
                     pendingMusicCandidates.size(), lastAudioError.c_str());
                ets1::appendGameLog(storagePaths,
                    "AUDIO ERROR: all staged candidates failed: " + lastAudioError);
            }
            pendingMusicCandidates.clear();
        } else {
            LOGE("No supported OGG/MP3/WAV audio candidates found in base.scs");
            ets1::appendGameLog(storagePaths, "AUDIO ERROR: no OGG/MP3/WAV audio candidates found");
        }
    }
    if (!loadDone) { ets1::setStartupProgress(loadProgress, false); return; }
    if (loadThread.joinable()) loadThread.join();
    ets1::setAssetBrowserData(pendingEntries, assetCatalog);
    if (pendingLobbyMesh.indices.empty()) hasLobbyMesh = false;
    if (hasLobbyMesh) {
        const bool uploaded = ets1::setLobbyModelParts(pendingLobbyMesh, pendingLobbyWheelMeshes);
        if (uploaded) {
            ets1::setShowroomStatus("TRUCK READY");
            LOGI("Showroom ready: bodyVertices=%zu bodyIndices=%zu detachedWheelMeshes=%zu",
                 pendingLobbyMesh.positions.size()/3,pendingLobbyMesh.indices.size(),pendingLobbyWheelMeshes.size());
            ets1::appendGameLog(storagePaths, "Showroom detached wheel mesh count: " + std::to_string(pendingLobbyWheelMeshes.size()));
        } else {
            hasLobbyMesh = false;
            ets1::setShowroomStatus("TRUCK GPU UPLOAD FAILED");
            LOGE("Showroom mesh decoded but GPU upload failed");
            ets1::appendGameLog(storagePaths,"SHOWROOM ERROR: GPU upload failed");
        }
    } else {
        ets1::setShowroomStatus("TRUCK MODEL NOT SUPPORTED YET");
    }
    if (!pendingLobbyTextures.empty()) {
        uint32_t maxMaterial = 0;
        for (const auto& pending : pendingLobbyTextures) {
            maxMaterial = std::max(maxMaterial, pending.materialIndex);
            for (uint32_t alias : pending.aliases) maxMaterial = std::max(maxMaterial, alias);
        }
        std::vector<unsigned int> texturesByMaterial(static_cast<size_t>(maxMaterial) + 1, 0);
        for (auto& pending : pendingLobbyTextures) {
            std::string error;
            const GLuint texture = ets1::uploadDdsTexture(pending.decoded, &error);
            if (texture != 0) {
                texturesByMaterial[pending.materialIndex] = texture;
                for (uint32_t alias : pending.aliases) texturesByMaterial[alias] = texture;
                lobbyTextures.push_back(texture);
                ets1::setTextureStyle(texture, pending.tint[0], pending.tint[1], pending.tint[2],
                                      pending.mode == 1 ? 0.55f : 1.f, pending.mode);
                LOGI("Showroom material texture uploaded: material=%u size=%ux%u",
                     pending.materialIndex, pending.decoded.info.width, pending.decoded.info.height);
            } else {
                LOGE("Showroom material texture upload failed for material %u: %s",
                     pending.materialIndex, error.c_str());
            }
            // Retain decoded CPU copies until process shutdown. If Android destroys
            // and recreates the EGL context, pollLoading() can re-upload these maps.
        }
        ets1::setLobbyMaterialTextures(texturesByMaterial);
    }
    if (hasTexture) {
        std::string error;
        diagnosticTexture = ets1::uploadDdsTexture(pendingTexture, &error);
        if (diagnosticTexture != 0) ets1::setDiagnosticTexture(diagnosticTexture);
    }
    ets1::setStartupProgress(1.0f, true);
    uiApplied = true;
}

static void handleCmd(android_app* app, int32_t cmd) {
    if ((cmd == APP_CMD_CONFIG_CHANGED || cmd == APP_CMD_WINDOW_RESIZED) &&
        app->window && display != EGL_NO_DISPLAY && surface != EGL_NO_SURFACE) {
        const int width = ANativeWindow_getWidth(app->window);
        const int height = ANativeWindow_getHeight(app->window);
        ets1::resizeRenderer(width, height);
        LOGI("Display resized: %dx%d", width, height);
    } else if (cmd == APP_CMD_INIT_WINDOW && app->window) {
        if (!initEgl(app->window)) {
            LOGE("EGL initialization failed");
            return;
        }
        javaVm = app->activity->vm;
        appWindowStart = std::chrono::steady_clock::now();
        ets1::initRenderer(app->activity->assetManager);
        ets1::resizeRenderer(ANativeWindow_getWidth(app->window),
                             ANativeWindow_getHeight(app->window));
        const ets1::DeviceCapabilities device = ets1::detectDeviceCapabilities();
        configureRuntimeBudgets(device);
        std::string storageError;
        const std::string appFilesPath = app->activity->externalDataPath
            ? app->activity->externalDataPath : app->activity->internalDataPath;
        if (!ets1::initializeStorage(appFilesPath, storagePaths, &storageError)) {
            LOGE("Storage initialization failed: %s", storageError.c_str());
        } else {
            installCrashLogging();
            LOGI("Euro Truck Simulator native logging initialized: %s", storagePaths.log.c_str());
            ets1::appendGameLog(storagePaths, "Hachiroku Official - Euro Truck Simulator started");
            ets1::appendGameLog(storagePaths, "Session mode: OFFLINE READY (online is optional)");
            ets1::appendGameLog(storagePaths, "User folders: Documents, Metadata, Others");
        }
        refreshSaveSlots();
        if (!storagePaths.root.empty()) {
            ets1::ProfileStore profiles(storagePaths.root + "/profiles");
            const auto items = profiles.list();
            ets1::DriverProfile active;
            const std::string activeId = profiles.active(active) ? active.id : std::string();
            ets1::setDriverProfiles(items, activeId);
        }
        graphicsConfigPath = storagePaths.config.empty()
            ? std::string(app->activity->internalDataPath) + "/graphics.cfg"
            : storagePaths.config;
        graphicsSettings = ets1::loadGraphicsSettings(graphicsConfigPath, device);
        if (!ets1::saveGraphicsSettings(graphicsConfigPath, graphicsSettings)) {
            LOGE("Could not save graphics settings to %s", graphicsConfigPath.c_str());
            ets1::appendGameLog(storagePaths, "ERROR: Could not save graphics config");
        }
        ets1::loadUiPrefs(storagePaths.documents + "/ui.cfg");
        ets1::setLogoFile((storagePaths.metadata + "/logo.png").c_str());
        if (!loadStarted) {
            musicDataReady.store(false,std::memory_order_release);
            musicAttempted = false;
            loadStarted = true;
            loadThread = std::thread(loadGameData, std::string(appFilesPath));
        }
        uiApplied = false;
        const char* gpu = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        char startupSummary[384];
        std::snprintf(startupSummary, sizeof(startupSummary),
                      "Graphics preset=%s scale=%d%% RAM=%dMB CPU-cores=%d maxTexture=%d display=%dx%d GPU=%s GL=%s",
                      ets1::presetName(graphicsSettings.preset), graphicsSettings.renderScalePercent,
                      device.totalRamMb, device.cpuCores, device.maxTextureSize,
                      ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window),
                      gpu ? gpu : "unknown", version ? version : "unknown");
        ets1::appendGameLog(storagePaths, startupSummary);
        LOGI("Preset=%s scale=%d%% RAM=%dMB CPU-cores=%d maxTexture=%d display=%dx%d GPU=%s GL=%s",
             ets1::presetName(graphicsSettings.preset), graphicsSettings.renderScalePercent,
             device.totalRamMb, device.cpuCores, device.maxTextureSize,
             ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window),
             gpu ? gpu : "unknown", version ? version : "unknown");
    } else if (cmd == APP_CMD_TERM_WINDOW) {
        for (GLuint texture : lobbyTextures) ets1::destroyGlTexture(texture);
        lobbyTextures.clear();
        ets1::setLobbyMaterialTextures({});
        if (diagnosticTexture != 0) {
            ets1::destroyGlTexture(diagnosticTexture);
            diagnosticTexture = 0;
        }
        ets1::shutdownRenderer();
        destroyEgl();
    }
}

static bool quitting = false;
static void (*previousFocus)(ANativeActivity*, int) = nullptr;

// dipanggil di UI thread, jadi aman memanggil View lewat JNI
static void onFocus(ANativeActivity* activity, int focused) {
    if (focused) {
        JNIEnv* env = activity->env;
        jclass activityClass = env->GetObjectClass(activity->clazz);
        jobject window = env->CallObjectMethod(activity->clazz, env->GetMethodID(activityClass, "getWindow", "()Landroid/view/Window;"));
        jobject view = env->CallObjectMethod(window, env->GetMethodID(env->GetObjectClass(window), "getDecorView", "()Landroid/view/View;"));
        // immersive sticky + fullscreen + sembunyikan tombol navigasi
        env->CallVoidMethod(view, env->GetMethodID(env->GetObjectClass(view), "setSystemUiVisibility", "(I)V"), 0x1706);
        env->DeleteLocalRef(view); env->DeleteLocalRef(window); env->DeleteLocalRef(activityClass);
    }
    if (previousFocus) previousFocus(activity, focused);
}

void android_main(android_app* app) {
    previousFocus = app->activity->callbacks->onWindowFocusChanged;
    app->activity->callbacks->onWindowFocusChanged = onFocus;
    app_dummy();
    app->onAppCmd = handleCmd;
    app->onInputEvent = handleInput;
    while (true) {
        int events = 0;
        android_poll_source* source = nullptr;
        const int ident = ALooper_pollOnce(display == EGL_NO_DISPLAY ? -1 : 0,
                                           nullptr, &events,
                                           reinterpret_cast<void**>(&source));
        if (ident >= 0 && source) source->process(app, source);
        if (app->destroyRequested) {
            // state global tidak boleh terbawa ke pembukaan berikutnya
            ets1::appendGameLog(storagePaths, "Activity destroyed, closing process");
            _exit(0);
        }
        if (display != EGL_NO_DISPLAY && surface != EGL_NO_SURFACE) {
            const int requestedVsync = graphicsSettings.vsync ? 1 : 0;
            if (requestedVsync != appliedVsync) {
                if (eglSwapInterval(display, requestedVsync) == EGL_TRUE) {
                    appliedVsync = requestedVsync;
                    LOGI("VSync %s", requestedVsync ? "enabled" : "disabled");
                } else {
                    LOGE("Could not apply VSync setting (requested=%d)", requestedVsync);
                }
            }
            pollLoading();
            ets1::drawFrame(graphicsSettings);
            if (ets1::consumeQuitRequest()) {
                ANativeActivity_finish(app->activity);
                quitting = true;
            }
            if (eglSwapBuffers(display, surface) != EGL_TRUE) {
                LOGE("eglSwapBuffers failed");
                ets1::shutdownRenderer();
                destroyEgl();
            }
        }
    }
}
