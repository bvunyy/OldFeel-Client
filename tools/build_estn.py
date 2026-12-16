"""Rebuilds the ESTN shader set from the installed game's materials (run after a Minecraft update).
usage: python build_estn.py [game Content folder]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shaderbuild
game = sys.argv[1] if len(sys.argv) > 1 else r'C:\XboxGames\Minecraft for Windows_1\Content'
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
mats = os.path.join(game, 'data', 'renderer', 'materials')
out = os.path.join(proj, 'shaders', 'out')
kit = {}
for m in ('Sky', 'SunMoon', 'Stars', 'Clouds', 'RenderChunk'):
    kit[m] = shaderbuild.build(mats, out, m, os.path.join(proj, 'shaders', 'estn', m + '.hlsl'))
n = shaderbuild.write_kit(os.path.join(proj, 'shaders', 'kit', 'estn.kit'), kit)
print(f'kit: {n} compiled shaders for {sum(len(v) for v in kit.values())} slots -> shaders\\kit\\estn.kit')
print('done: rebuild the project so the client carries the new kit')
