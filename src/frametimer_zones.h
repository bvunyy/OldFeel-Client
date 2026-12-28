#pragma once
#include "frametimer.h"
#include "zonestats.h"

// The game's functions the frame timer looks at, by the names their profiler zones carry. All take
// at most 8 whole-number or pointer arguments (zones::timed passes exactly those through), so never add
// one with a float or by-value argument here.
// maxSize: helpers the compiler may inline into something bigger; only used when still this small.
struct TimedZone { int id; const char* label; const char* signature; bool isVirtual; bool countOnly = false; bool wait = false; unsigned maxSize = 0; };

enum { ZONE_LOOP = 0, ZONE_PLAY_SCREEN = 5, ZONE_FRAME_END = 15, ZONE_WAIT_RENDER = 16, ZONE_PARTICLES = 21, ZONE_WEATHER = 25 };

#define OF_INSERT(D) "void __cdecl mce::framebuilder::FrameBuilder::insert(const TDescription &) [TDescription = mce::framebuilder::" D "]"
inline const TimedZone TIMED_ZONES[] = {
    { ZONE_LOOP, "Main loop, everything else", "virtual void __cdecl MinecraftGame::update(void)", true },
    { 1,  "World tick (entities, movement)", "virtual void __cdecl Level::tick(void)", true },
    { 2,  "World tick: blocks and chunks", "virtual void __cdecl Dimension::tick(void)", true },
    { 4,  "End of frame", "void __cdecl MinecraftGame::endFrame(void)", false },
    { ZONE_PLAY_SCREEN, "In-game screen", "virtual void __cdecl InGamePlayScreen::render(ScreenContext &, const FrameRenderObject &)", true },
    { 6,  "Preparing the world for drawing", "virtual void __cdecl InGamePlayScreen::_renderLevelPrep(ScreenContext &, LevelRenderer &, Actor &)", true },
    { 7,  "World drawing: set-up", "virtual void __cdecl InGamePlayScreen::_renderLevel(ScreenContext &, const FrameRenderObject &)", true },
    { 8,  "Choosing and queueing chunks", "void __cdecl LevelBuilder::startLevelBuildForThisFrame(const LevelRenderPreRenderUpdateParameters &, const bool)", false },
    { 9,  "Camera and sky set-up", "virtual void __cdecl LevelRendererPlayer::preRenderUpdate(ScreenContext &, LevelRenderPreRenderUpdateParameters &)", true },
    { 10, "Shadow set-up", "virtual void __cdecl LevelRendererShadowCamera::preRenderUpdate(ScreenContext &, LevelRenderPreRenderUpdateParameters &)", true },
    { 11, "World drawing: chunks, sky, particles", "virtual void __cdecl LevelRendererCamera::render(BaseActorRenderContext &, const ViewRenderObject &, IClientInstance &)", true },
    { 12, "World drawing: mobs and players", "virtual void __cdecl DataDrivenRenderer::render(BaseActorRenderContext &, ActorRenderData &)", true },
    { 13, "Animated textures", "virtual void __cdecl TickingTextureStage::render(ScreenContext &, const FrameRenderObject &)", true },
    { 14, "HUD and menus", "virtual void __cdecl UIScene::render(ScreenContext &, const FrameRenderObject &)", true },
    { ZONE_FRAME_END, "Handing the frame to the render thread", "virtual void __cdecl mce::framebuilder::BgfxFrameBuilder::endFrame(FrameBuilderContext &&)", true },
    { ZONE_WAIT_RENDER, "Waiting for the render thread", "void __cdecl dragon::tasks::GraphicsTasks::waitForPreviousFrame(void)", false, false, true },
    { 17, "Render thread: drawing", "void __cdecl dragon::tasks::GraphicsTasks::_render(void)", false },
    { ZONE_PARTICLES, "Particle batches", OF_INSERT("RenderParticleDescription"), false, true, false, 0x200 },
    { 22, "Mob and player batches", OF_INSERT("RenderBatchActorDescription"), false, true, false, 0x200 },
    { 23, "Chunk layers", OF_INSERT("RenderChunkGeometryDescription"), false, true, false, 0x200 },
    { 24, "HUD pieces", OF_INSERT("RenderUIMeshDescription"), false, true, false, 0x200 },
    { ZONE_WEATHER, "Rain and snow layers", OF_INSERT("RenderWeatherDescription"), false, true, false, 0x200 },
};
#undef OF_INSERT
