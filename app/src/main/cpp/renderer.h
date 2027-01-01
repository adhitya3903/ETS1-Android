#pragma once
#include "graphics_settings.h"
#include "scs_model.h"
#include <android/asset_manager.h>
#include "scs_asset_catalog.h"
#include "profile_store.h"
#include <string>
#include <vector>

namespace ets1 {
// mode: 0 biasa/cat, 1 kaca, 2 bayangan
void setTextureStyle(unsigned int texture, float r, float g, float b, float a, int mode);
bool initRenderer(AAssetManager* assetManager);
void resizeRenderer(int width, int height);
void drawFrame(const GraphicsSettings& settings);
void handleTouch(float x, float y, int action, GraphicsSettings& settings);
void setDiagnosticTexture(unsigned int texture);
bool setLobbyModel(const StaticMesh& mesh);
bool setLobbyModelParts(const StaticMesh& body, const std::vector<StaticMesh>& detachedParts);
void setShowroomStatus(const std::string& status);
void setLobbyMaterialTexture(unsigned int texture);
void setLobbyMaterialTextures(const std::vector<unsigned int>& texturesByPiece);
void setAssetBrowserData(const std::vector<std::string>& assets, const AssetCatalog& catalog);
void setSaveGameSlots(const std::vector<std::string>& slots);
void setDriverProfiles(const std::vector<DriverProfile>& profiles, const std::string& activeId);
bool consumeProfileSelectionRequest(std::string& profileId);
void setLogoFile(const char* path);
void loadUiPrefs(const std::string& path);
void setStartupProgress(float progress, bool finished);
bool consumeDeleteSaveRequest();
bool consumeLoadSaveRequest();
bool consumeNewProfileRequest();
size_t selectedSaveGameIndex();
void removeSaveGameSlot(size_t index);
std::string takeSelectedAssetPath();
bool consumeQuitRequest();
void shutdownRenderer();
}
