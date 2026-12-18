#pragma once
#include <windows.h>

// Finds the game's two hurt-camera functions by signature and creates their hooks.
// Returns how many were hooked (0-2); reasons for misses go to the log.
int installHurtCam();
int installShaderSwap(HMODULE self);   // shaders/<set>/*.material.bin replace the game's; returns hooks made
int installVsync();                    // DXGI swap chain / Present hooks for vsync_off; returns factory hooks made
int installCull();                     // entity culling hook (DataDrivenRenderer::render); returns hooks made
