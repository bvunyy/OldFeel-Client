#pragma once
#include <windows.h>
#include <cstdint>

// Finds a game function by its profiler zone: the zone record points at the function's signature
// string (e.g. "virtual void __cdecl DataDrivenRenderer::render(BaseActorRenderContext &, ActorRenderData &)"),
// and the code that references the record lies inside the function. Survives most game updates.
// Returns nullptr when the string, record or reference isn't there.
uint8_t* findByProfilerSignature(HMODULE mod, const char* signature);
