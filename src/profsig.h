#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>

// Finds a game function by its profiler zone: the zone record points at the function's signature
// string (e.g. "virtual void __cdecl DataDrivenRenderer::render(BaseActorRenderContext &, ActorRenderData &)"),
// and the code that references the record lies inside the function. Survives most game updates.
// Returns nullptr when the string, record or reference isn't there.
uint8_t* findByProfilerSignature(HMODULE mod, const char* signature);

// The same for many functions in one pass over the game (about a second). out[i] = every function that
// holds the zone of signatures[i]: more than one, or a bigger one, when the compiler inlined it.
struct ZoneFunction { uint8_t* start; uint32_t size; bool inVtable; };
std::vector<std::vector<ZoneFunction>> findZoneFunctions(HMODULE mod, const std::vector<const char*>& signatures);
