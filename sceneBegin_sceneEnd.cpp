// This file requires to be saved in UTF-8 BOM, as it includes Chinese strings

#include <sstream>
#include <vector>

#include <Windows.h>
#include <intrin.h>
#include <d3d9.h>

#include "MinHook.h"

#include "sceneBegin_sceneEnd.h"
#include "glyphText.h"
#include "utf8_to_utf16.h"
#include "Vanilla1121_functions.h"
#include "FPScap.h"

static const glyphText::Face* scene_fallbackFace = NULL;
static const glyphText::Face* scene_selectedFace = NULL;
static std::list<worldText::Floating> floatingTexts{};
static std::unordered_map<uint64_t, worldText::CritsGroup> critsGroups{};
static std::list<worldText::Floating> smallFloatingTexts{};
static std::unordered_map<std::string, worldText::Portrait> portraitTexts{};
static bool scene_checkIfD3D = false;
static std::string scene_disableReason{};

// Google Gemini suggests skipping rendering text for a few frames after the device is set up.
// It suggests that the game might need a few frames to finish its GPU initialization.
// https://codeberg.org/konaka/UnitXP_SP3/issues/13 reports this solution works
static int scene_delayDetouredSceneEnd = 2;

// There is one player reporting even with Gemini's delaying render, the game still froze on loading screen on Windows 10 22H2 with DirectX 9
// His loading progress bar was stuck at a quite early stage ( less than 25% )
// We try delaying until PLAYER_ENTERING_WORLD
int scene_inWorld = 0;
bool scene_needUnload = false;

// It is observed that when using software cursor, sceneEnd() would be called twice per frame
// However as nampower is also hooking into sceneEnd(), so we can't check RET address
// So we hook into gxDevice_scenePresent() which is right before the presenting sceneEnd() to toogle a flag
static bool scene_isPresenting = false;

LPDIRECT3DDEVICE9 scene_lastDXdevice = NULL;
bool scene_needReloadFont = true;
bool scene_isEnabled = false;
bool scene_hideEXPtext = false;
int scene_fontSize = 36;
// ChatGPT: Microsoft YaHei is an Unicode font and it exists even on English Windows Vista
const static std::string scene_fallbackFontName{ u8"Microsoft YaHei" };
std::string scene_userSelectedFontName{ scene_fallbackFontName };
// Unit frame portrait hit text has its own font; the addon sends the saved values on load
std::string scene_portraitFontName{ scene_fallbackFontName };
int scene_portraitFontSize = 28;

void scene_init() {
    scene_isEnabled = true;
}

// Textures of the texts belong to the device, so they go before it does
static void scene_unload() {
    floatingTexts.clear();
    smallFloatingTexts.clear();
    critsGroups.clear();
    portraitTexts.clear();
    scene_needUnload = false;
    scene_lastDXdevice = NULL;
}

void scene_end() {
    scene_unload();
    scene_isEnabled = false;
}

// --- Blizzard font from the game's MPQ -------------------------------------
// Storm (MPQ) functions inside WoW.exe 1.12.1 (statically linked, __stdcall).
typedef BOOL (__stdcall* SFILEOPENFILEEX)(HANDLE hMpq, const char* name, DWORD scope, HANDLE* phFile);
typedef DWORD(__stdcall* SFILEGETFILESIZE)(HANDLE hFile, DWORD* pHigh);
typedef BOOL (__stdcall* SFILEREADFILE)(HANDLE hFile, void* buf, DWORD toRead, DWORD* pRead, LPOVERLAPPED ov, int unused);
typedef BOOL (__stdcall* SFILECLOSEFILE)(HANDLE hFile);

static auto p_SFileOpenFileEx  = reinterpret_cast<SFILEOPENFILEEX>(0x6477C0);
static auto p_SFileGetFileSize = reinterpret_cast<SFILEGETFILESIZE>(0x6487F0);
static auto p_SFileReadFile    = reinterpret_cast<SFILEREADFILE>(0x648460);
static auto p_SFileCloseFile   = reinterpret_cast<SFILECLOSEFILE>(0x648730);

// The fonts the client ships in its Fonts directory. They can be picked by file name, and Friz Quadrata also by family name.
static const char* const scene_clientFonts[] = { "FRIZQT__", "ARIALN", "MORPHEUS", "SKURRI" };
static const char* const scene_blizzardFontFamily = "Friz Quadrata TT";

static bool scene_blizzardFontTried = false;
bool scene_blizzardFontLoaded = false;

static std::vector<uint8_t> scene_readClientFont(const char* stem) {
    std::vector<uint8_t> data{};
    HANDLE hFile = NULL;
    std::string path = std::string("Fonts\\") + stem + ".TTF";
    // hMpq = NULL searches all open archives; scope 0 = MPQ only
    if (!p_SFileOpenFileEx(NULL, path.c_str(), 0, &hFile) || hFile == NULL) {
        return data;
    }

    DWORD size = p_SFileGetFileSize(hFile, NULL);
    if (size > 0 && size < 16 * 1024 * 1024) {
        data.resize(size);
        DWORD got = 0;
        if (!p_SFileReadFile(hFile, data.data(), size, &got, NULL, 0) || got != size) {
            data.clear();
        }
    }
    p_SFileCloseFile(hFile);
    return data;
}

// Lazy: MPQs are not open yet in DllMain. By the time fonts are built we are in the world.
static void scene_ensureBlizzardFont() {
    if (scene_blizzardFontTried) {
        return;
    }
    scene_blizzardFontTried = true;

    for (const char* stem : scene_clientFonts) {
        std::vector<uint8_t> data = scene_readClientFont(stem);
        if (data.empty()) {
            continue;
        }
        if (std::string(stem) == scene_clientFonts[0]) {
            glyphText::addFace(scene_blizzardFontFamily, std::vector<uint8_t>(data));
        }
        glyphText::addFace(stem, std::move(data));
    }

    scene_blizzardFontLoaded = glyphText::face(scene_blizzardFontFamily) != NULL;
    if (scene_blizzardFontLoaded && scene_userSelectedFontName == scene_fallbackFontName) {
        scene_userSelectedFontName = scene_blizzardFontFamily;
    }
}

bool scene_reloadFont() {
    scene_ensureBlizzardFont();
    if (scene_isEnabled == false) {
        return false;
    }

    scene_fallbackFace = glyphText::face(scene_fallbackFontName);
    if (scene_fallbackFace == NULL) {
        scene_isEnabled = false;
        scene_disableReason = u8"Failed to load the fallback font. This is usually due to an imcomplete installation of the Windows operating system.";
        return false;
    }

    scene_selectedFace = glyphText::face(scene_userSelectedFontName);
    if (scene_selectedFace == NULL) {
        scene_userSelectedFontName = scene_fallbackFontName;
        scene_selectedFace = scene_fallbackFace;
    }

    scene_needReloadFont = false;
    return true;
}

// The selected face when it has every glyph of the text, otherwise the fallback face
static const glyphText::Face* scene_faceFor(const std::string& text) {
    return glyphText::covers(scene_selectedFace, utf8_to_utf16(text)) ? scene_selectedFace : scene_fallbackFace;
}

// Normal text is scene_fontSize; the crit and the small floating texts are offset from it
static glyphText::Font scene_font(const glyphText::Face* face, int sizeOffset) {
    return { face, static_cast<float>(scene_fontSize + sizeOffset) };
}

SCENEBEGIN p_sceneBegin = reinterpret_cast<SCENEBEGIN>(0x5a1680);
SCENEBEGIN p_original_sceneBegin = NULL;
void __fastcall detoured_sceneBegin(uint32_t CGxDevice, void* ignored, uint32_t unknown) {
    if (scene_isEnabled == false) {
        p_original_sceneBegin(CGxDevice, unknown);
        return;
    }

    if (scene_checkIfD3D == false) {
        static char tempBuffer[64] = {};

        int len = GetClassNameA(vanilla1121_gameWindow(), tempBuffer, 64);
        if (len == 0) {
            p_original_sceneBegin(CGxDevice, unknown);
            return;
        }

        std::string currentAPI{ tempBuffer };

        if (currentAPI.find(u8"D3d") == std::string::npos) {
            scene_isEnabled = false;
            p_original_sceneBegin(CGxDevice, unknown);
            std::stringstream ss{};
            ss << "UnitXP_SP3 supports only the \"direct3d\" renderer. Currently the game is using \"" << currentAPI << "\".";
            scene_disableReason = ss.str();
            return;
        }
        else {
            scene_checkIfD3D = true;
        }
    }

    LPDIRECT3DDEVICE9 gDevice = reinterpret_cast<LPDIRECT3DDEVICE9>(vanilla1121_d3dDevice(vanilla1121_gxDevice()));
    if (gDevice == NULL || (reinterpret_cast<uintptr_t>(gDevice) & 1) != 0) {
        p_original_sceneBegin(CGxDevice, unknown);
        return;
    }

    uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    retAddressCheck(ret);

    if (ret == 0x5a1a27) {
        // We are at right after IDirect3DDevice9::Present()
        if (scene_needUnload) {
            scene_unload();
        }

        if (scene_needReloadFont && scene_inWorld == 1) {
            scene_reloadFont();
        }
        p_original_sceneBegin(CGxDevice, unknown);
        return;
    }

    if (ret == 0x5a256d) {
        // We are in CGxDeviceD3d::IStateSetD3DDefaults()
        p_original_sceneBegin(CGxDevice, unknown);
        return;
    }

    p_original_sceneBegin(CGxDevice, unknown);
}

// The texts are in the managed pool, so they survive IDirect3DDevice9::Reset() and only need to go with the device.
RELEASED3DRESOURCES p_releaseD3dResources = reinterpret_cast<RELEASED3DRESOURCES>(0x599900);
RELEASED3DRESOURCES p_original_releaseD3dResources = NULL;
void __fastcall detoured_releaseD3dResources(uint32_t self, void* ignored, int flag) {
    // flag == 0 when d3dDevice->Reset()
    // flag == 1 when DestroyD3dDevice()
    if (flag == 1) {
        scene_unload();
    }

    p_original_releaseD3dResources(self, flag);
}

ISCENEEND p_sceneEnd = reinterpret_cast<ISCENEEND>(0x5a17a0);
ISCENEEND p_original_sceneEnd = NULL;
void __fastcall detoured_sceneEnd(uint32_t CGxDevice, void* ignored) {
    if (scene_inWorld != 1) {
        p_original_sceneEnd(CGxDevice);
        return;
    }

    if (scene_isPresenting == false) {
        p_original_sceneEnd(CGxDevice);
        return;
    }
    else {
        scene_isPresenting = false;
    }

    if (scene_delayDetouredSceneEnd <= 0
        && *reinterpret_cast<uint32_t*>(CGxDevice + 0x3a38) != NULL
        && scene_isEnabled == true) {
        LPDIRECT3DDEVICE9 dxDevice = reinterpret_cast<LPDIRECT3DDEVICE9>(vanilla1121_d3dDevice(CGxDevice));
        if (dxDevice == NULL || (reinterpret_cast<uintptr_t>(dxDevice) & 1) != 0) {
            p_original_sceneEnd(CGxDevice);
            return;
        }
        scene_lastDXdevice = dxDevice;

        // First iteration does not draw but only update RECT for overlapping test
        for (auto it = critsGroups.begin(); it != critsGroups.end();) {
            if (it->second.update() == -1) {
                it = critsGroups.erase(it);
                continue;
            }
            it++;
        }

        const bool anyText = !smallFloatingTexts.empty() || !floatingTexts.empty() || !critsGroups.empty() || !portraitTexts.empty();
        if (anyText) {
            glyphText::begin(scene_lastDXdevice);
        }
        {
            for (auto it = smallFloatingTexts.begin(); it != smallFloatingTexts.end();) {
                int update = it->update();

                if (update == -1) {
                    it = smallFloatingTexts.erase(it);
                    continue;
                }

                if (update > 0) {
                    for (auto jt = critsGroups.begin(); jt != critsGroups.end(); jt++) {
                        if (jt->second.intersect(it->m_rect)) {
                            update = 0;
                            break;
                        }
                    }
                }

                if (update > 0) {
                    it->draw();
                }
                it++;
            }


            for (auto it = floatingTexts.begin(); it != floatingTexts.end();) {
                int update = it->update();

                if (update == -1) {
                    it = floatingTexts.erase(it);
                    continue;
                }

                if (update > 0) {
                    for (auto jt = critsGroups.begin(); jt != critsGroups.end(); jt++) {
                        RECT r = {};
                        if (jt->second.intersect(it->m_rect)) {
                            update = 0;
                            break;
                        }
                    }
                }

                if (update > 0) {
                    it->draw();
                }
                it++;
            }


            for (auto it = critsGroups.begin(); it != critsGroups.end();) {
                int update = it->second.update();

                if (update == -1) {
                    it = critsGroups.erase(it);
                    continue;
                }
                if (update > 0) {
                    it->second.draw();
                }
                it++;
            }

            for (auto it = portraitTexts.begin(); it != portraitTexts.end();) {
                if (it->second.expired()) {
                    it = portraitTexts.erase(it);
                    continue;
                }
                it->second.draw();
                it++;
            }
        }
        if (anyText) {
            glyphText::end();
        }
    }

    if (scene_delayDetouredSceneEnd > 0) {
        --scene_delayDetouredSceneEnd;
    }

    p_original_sceneEnd(CGxDevice);

    FPScap();
}

static void sortAddNewFloatingText(worldText::Floating& newText, std::list<worldText::Floating>& list, std::list<worldText::Floating>& secondListToCheck) {
    int maxOverlapHeight = -1;
    for (auto it = list.begin(); it != list.end(); ++it) {
        RECT r = {};
        if (IntersectRect(&r, &newText.m_rect, &it->m_rect)) {
            int intersectHeight = r.bottom - r.top;
            if (intersectHeight > maxOverlapHeight) {
                maxOverlapHeight = intersectHeight;
            }
        }
    }

    if (maxOverlapHeight > 0) {
        for (auto it = list.begin(); it != list.end(); ++it) {
            it->fastForward(maxOverlapHeight);
        }
    }

    list.push_back(newText);

    maxOverlapHeight = -1;
    for (auto it = secondListToCheck.begin(); it != secondListToCheck.end(); ++it) {
        RECT r = {};
        if (IntersectRect(&r, &newText.m_rect, &it->m_rect)) {
            int intersectHeight = r.bottom - r.top;
            if (intersectHeight > maxOverlapHeight) {
                maxOverlapHeight = intersectHeight;
            }
        }
    }

    if (maxOverlapHeight > 0) {
        for (auto it = secondListToCheck.begin(); it != secondListToCheck.end(); ++it) {
            it->fastForward(maxOverlapHeight);
        }
    }
}

static std::unordered_map<int, std::string> worldTextHistory{};
CREATEWORLDTEXT p_createWorldText = reinterpret_cast<CREATEWORLDTEXT>(0x6c73f0);
CREATEWORLDTEXT p_original_createWorldText = NULL;
bool scene_useXP3combatText = false;
void __fastcall detoured_createWorldText(uint32_t self, void* ignored, int type, char const* text, uint32_t color, uint32_t unknown) {
    if (scene_hideEXPtext && type == 4) {
        return;
    }

    if (scene_inWorld != 1) {
        p_original_createWorldText(self, type, text, color, unknown);
        return;
    }

    if (false == scene_useXP3combatText) {
        p_original_createWorldText(self, type, text, color, unknown);
        return;
    }

    if (false == scene_isEnabled) {
        p_original_createWorldText(self, type, text, color, unknown);
        return;
    }

    if (scene_lastDXdevice == NULL || scene_fallbackFace == NULL) {
        p_original_createWorldText(self, type, text, color, unknown);
        return;
    }

    uint64_t stickToGUID = *reinterpret_cast<uint64_t*>(self + 0x10);
    if (stickToGUID == 0) {
        stickToGUID = vanilla1121_unitGUID("player");
    }

    const glyphText::Face* face = scene_faceFor(text);

    int r = 255;
    int g = 255;
    int b = 255;
    if (color != 0 && (color & 1) == 0) {
        r = (color >> 8) & 0xff;
        g = (color >> 16) & 0xff;
        b = (color >> 24) & 0xff;
    }

    // type:
    // 0 attack/heal
    // 1 absorb
    // 2 crit
    // 3 dodge
    // 4 exp
    // 5 honor
    switch (type) {
    case 0:
    case 1:
    case 3:
    case 4:
    case 5:
    {
        if (type == 4) {
            r = 0xff;
            g = 0x33;
            b = 0xcc;
        }
        else if (type == 5) {
            r = 239;
            g = 191;
            b = 4;
        }

        worldText::Floating newText(text, stickToGUID, r, g, b, 255, worldText::up, scene_font(face, 0), scene_lastDXdevice);
        sortAddNewFloatingText(newText, floatingTexts, smallFloatingTexts);
        return;
    }
    case 2:
    {
        auto it = critsGroups.find(stickToGUID);
        if (it == critsGroups.end()) {
            worldText::CritsGroup newGroup(stickToGUID, scene_font(face, 0), scene_font(face, 15), scene_lastDXdevice);
            it = critsGroups.insert({ stickToGUID, newGroup }).first;
        }

        it->second.add(text, r, g, b, 255);
        return;
    }
    default:
    {
        std::stringstream ss{};
        ss << type << " " << std::string(text);

        if (color != 0 && (color & 1) == 0) {
            uint32_t c = *reinterpret_cast<uint32_t*>(color);
            ss << " (" << c << ")";
        }
        uint64_t testGUID = *reinterpret_cast<uint64_t*>(self + 0x10);
        ss << "0x" << testGUID << " ";
        worldTextHistory.insert({ type, ss.str() });
        p_original_createWorldText(self, type, text, color, unknown);
        return;
    }
    }
}

void scene_addSmallFloatingText(std::string text, int r, int g, int b, int a, worldText::FLOATING_DIRECTION direction) {
    if (scene_inWorld != 1) {
        return;
    }
    if (scene_isEnabled == false) {
        return;
    }
    if (scene_lastDXdevice == NULL || scene_fallbackFace == NULL) {
        return;
    }

    worldText::Floating newText(text, vanilla1121_unitGUID("player"), r, g, b, a, direction, scene_font(scene_faceFor(text), -4), scene_lastDXdevice);
    sortAddNewFloatingText(newText, smallFloatingTexts, floatingTexts);
}

void scene_addCritText(std::string text, int r, int g, int b, int a) {
    if (scene_inWorld != 1) {
        return;
    }
    if (scene_isEnabled == false) {
        return;
    }
    if (scene_lastDXdevice == NULL || scene_fallbackFace == NULL) {
        return;
    }

    const glyphText::Face* face = scene_faceFor(text);

    uint64_t player = vanilla1121_unitGUID("player");

    auto it = critsGroups.find(player);
    if (it == critsGroups.end()) {
        worldText::CritsGroup newGroup(player, scene_font(face, 0), scene_font(face, 15), scene_lastDXdevice);
        it = critsGroups.insert({ player, newGroup }).first;
    }

    it->second.add(text, r, g, b, a);
}

// uiX/uiY are the text's center in screen UI units (frame coordinates times effective scale, origin bottom-left, 768 units tall).
// Returns true if the text was taken, so the caller knows whether to hide the game's own text.
bool scene_addPortraitText(const std::string& key, std::string text, int r, int g, int b, bool big, double uiX, double uiY) {
    if (scene_inWorld != 1 || scene_isEnabled == false) {
        return false;
    }
    if (scene_lastDXdevice == NULL || scene_fallbackFace == NULL) {
        return false;
    }

    RECT winSize = vanilla1121_gameClientRect();
    double pixelsPerUnit = static_cast<double>(winSize.bottom - winSize.top) / 768.0;
    int x = static_cast<int>(uiX * pixelsPerUnit);
    int y = static_cast<int>((winSize.bottom - winSize.top) - uiY * pixelsPerUnit);

    const glyphText::Face* face = glyphText::face(scene_portraitFontName);
    if (face == NULL || !glyphText::covers(face, utf8_to_utf16(text))) {
        face = scene_fallbackFace;
    }
    float size = static_cast<float>(big ? scene_portraitFontSize : scene_portraitFontSize - 4);
    worldText::Portrait portrait(text, r, g, b, { face, size }, scene_lastDXdevice, x, y);
    if (!portrait.valid()) {
        return false;
    }
    portraitTexts.insert_or_assign(key, std::move(portrait));
    return true;
}

void scene_onPlayerEnteringWorld() {
    scene_inWorld = 1;

    // Hooked here rather than in DllMain so every DLL loaded alongside has already patched its own functions;
    // this hook stacks on top of theirs instead of being refused or refusing them.
    static bool createWorldTextTried = false;
    if (!createWorldTextTried) {
        createWorldTextTried = true;
        if (MH_CreateHook(p_createWorldText, &detoured_createWorldText, reinterpret_cast<LPVOID*>(&p_original_createWorldText)) != MH_OK
            || MH_EnableHook(p_createWorldText) != MH_OK) {
            MessageBoxW(NULL, utf8_to_utf16(u8"Failed to hook createWorldText function.").data(), utf8_to_utf16(u8"UnitXP Service Pack 3").data(), MB_OK | MB_ICONINFORMATION | MB_SYSTEMMODAL);
        }
    }
}

void scene_onPlayerLeavingWorld() {
    scene_inWorld = 0;
    scene_needUnload = true;
}

GXDEVICESCENEPRESENT p_gxDevice_scenePresent = reinterpret_cast<GXDEVICESCENEPRESENT>(0x592430);
GXDEVICESCENEPRESENT p_original_gxDevice_scenePresent = NULL;
void __fastcall detoured_gxDevice_scenePresent(void* self, void* ignored, int unknown) {
    p_original_gxDevice_scenePresent(self, unknown);
    scene_isPresenting = true;
    return;
}

std::string scene_debugText() {
    std::stringstream ss{};

    if (worldTextHistory.size() > 0) {
        ss << "Unimplemented world text history:";
        for (auto& i : worldTextHistory) {
            ss << std::endl << i.second;
        }
    }

    if (scene_inWorld != 1) {
        ss << "Player is not in world (" << scene_inWorld << ")" << std::endl;
    }

    LPDIRECT3DDEVICE9 gDevice = reinterpret_cast<LPDIRECT3DDEVICE9>(vanilla1121_d3dDevice(vanilla1121_gxDevice()));

    ss << "Fonts state: " << reinterpret_cast<uint32_t>(gDevice) << "=" << reinterpret_cast<uint32_t>(scene_lastDXdevice) << " " << scene_needReloadFont << " " << scene_delayDetouredSceneEnd << std::endl;

    if (scene_disableReason.length() > 0) {
        ss << scene_disableReason << std::endl;
    }

    return ss.str();
}
