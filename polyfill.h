#pragma once

#include <synchapi.h>

#include <cstdint>
#include <string>
#include <sstream>

/* These are some hot spots that I think might help if I rewrite them.
* 
* Matrix/Vector calculation is not hooked here: wow_turbo replaces those functions, bit-exact with the
* game's own x87 code, and two DLLs detouring one prologue only stack their detours.
* 
* Blit functions transfer large data from memory to memory. The game's original logic is to use a REP MOVSQ to move large data,
* then switch to REP MOVSB to finish the tail. This was the optimal solution during 1996 - 2013.
* However in 2013, Intel deployed Enhanced REP MOVSB. Now REP MOVSB is faster, and it now requires a fixed heating up
* when it starts. So the original design is flipped. Replace them with std::memcpy and compile the mod with a modern compiler
* should fix it.
*/

extern uint64_t polyfill_debugCounter;
std::string getPolyfillDebug();

extern bool ERMS;
extern bool SSE2;
void polyfill_checkCPU();

typedef int(__fastcall* LUA_SQRT)(void*);
extern LUA_SQRT p_lua_sqrt;
extern LUA_SQRT p_original_lua_sqrt;
int __fastcall detoured_lua_sqrt(void* L);

typedef void(__fastcall* BLIT_HUB)(int*, int, uint32_t, uint32_t, int, uint32_t, uint32_t, int);
extern BLIT_HUB p_blit_hub;
extern BLIT_HUB p_original_blit_hub;
void __fastcall detoured_blit_hub(int* vec2size, int unknownFuncIndex, uint32_t srcAddr, uint32_t srcStep, int srcFormat, uint32_t dstAddr, uint32_t dstStep, int dstFormat);

typedef double(__fastcall* EVALUATEPOLYNOMIAL)(uint32_t, float*, float);
extern EVALUATEPOLYNOMIAL p_evaluatePolynomial;
extern EVALUATEPOLYNOMIAL p_original_evaluatePolynomial;
double __fastcall detoured_evaluatePolynomial(uint32_t count, float* coefficients, float factor);

typedef void(WINAPI* ENTERCRITICALSECTION)(LPCRITICAL_SECTION);
extern ENTERCRITICALSECTION p_enterCriticalSection;
extern ENTERCRITICALSECTION p_original_enterCriticalSection;
void WINAPI detoured_enterCriticalSection(LPCRITICAL_SECTION objPtr);

