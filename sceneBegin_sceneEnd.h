#pragma once

#include <unordered_map>
#include <list>
#include <string>

#include <d3d9.h>

#include "worldText.h"

extern bool scene_isEnabled;
extern bool scene_useXP3combatText;
extern bool scene_hideEXPtext;
extern int scene_fontSize;
extern int scene_portraitFontSize;
extern std::string scene_portraitFontName;
extern LPDIRECT3DDEVICE9 scene_lastDXdevice;
extern std::string scene_userSelectedFontName;
// The fonts are reloaded right after Present() is done, when the game is not between BeginScene() and EndScene().
extern bool scene_needReloadFont;
extern bool scene_needUnload;
extern int scene_inWorld;
void scene_init();
void scene_end();
bool scene_reloadFont();
void scene_addSmallFloatingText(std::string text, int r, int g, int b, int a, worldText::FLOATING_DIRECTION direction);
void scene_addCritText(std::string text, int r, int g, int b, int a);
bool scene_addPortraitText(const std::string& key, const std::string& text, int r, int g, int b, double alpha, bool big, double uiX, double uiY);
std::string scene_debugText();

void scene_onPlayerEnteringWorld();
void scene_onPlayerLeavingWorld();

// The technique of hooking __thiscall function is from: https://tresp4sser.wordpress.com/2012/10/06/how-to-hook-thiscall-functions/
// -- Pointer is __thiscall with 1st param being THIS
// -- The detoured function is __fastcall with 1st param being THIS, and 2nd param being IGNORED

typedef void(__thiscall* SCENEBEGIN)(uint32_t, uint32_t);
extern SCENEBEGIN p_sceneBegin;
extern SCENEBEGIN p_original_sceneBegin;
void __fastcall detoured_sceneBegin(uint32_t CGxDevice, void* ignored, uint32_t unknown);

typedef void(__thiscall* ISCENEEND)(uint32_t);
extern ISCENEEND p_sceneEnd;
extern ISCENEEND p_original_sceneEnd;
void __fastcall detoured_sceneEnd(uint32_t CGxDevice, void* ignored);

typedef void(__thiscall* GXDEVICESCENEPRESENT)(void*, int);
extern GXDEVICESCENEPRESENT p_gxDevice_scenePresent;
extern GXDEVICESCENEPRESENT p_original_gxDevice_scenePresent;
void __fastcall detoured_gxDevice_scenePresent(void* self, void* ignored, int unknown);

typedef void(__thiscall* RELEASED3DRESOURCES)(uint32_t, int);
extern RELEASED3DRESOURCES p_releaseD3dResources;
extern RELEASED3DRESOURCES p_original_releaseD3dResources;
void __fastcall detoured_releaseD3dResources(uint32_t self, void* ignored, int flag);

typedef void(__thiscall* CREATEWORLDTEXT)(uint32_t, int, char const*, uint32_t, uint32_t);
extern CREATEWORLDTEXT p_createWorldText;
extern CREATEWORLDTEXT p_original_createWorldText;
void __fastcall detoured_createWorldText(uint32_t self, void* ignored, int type, char const* text, uint32_t color, uint32_t unknown);
