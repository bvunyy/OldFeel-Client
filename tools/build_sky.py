"""Builds the OldFeel sky shader (LegacyCubemap: height fix + four-sky sheets by time of day) and its
kit for the client. usage: python build_sky.py [game Content folder]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shaderbuild
game = sys.argv[1] if len(sys.argv) > 1 else r'C:\XboxGames\Minecraft for Windows_1\Content'
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
mats = os.path.join(game, 'data', 'renderer', 'materials')
out = os.path.join(proj, 'shaders', 'out_sky')
kit = {'LegacyCubemap': shaderbuild.build(mats, out, 'LegacyCubemap', os.path.join(proj, 'shaders', 'sky', 'LegacyCubemap.hlsl'),
                                          extra_fragment_uniforms=('FogColor',))}
n = shaderbuild.write_kit(os.path.join(proj, 'shaders', 'kit', 'sky.kit'), kit)
print(f'sky kit: {n} compiled shaders -> shaders\\\\kit\\\\sky.kit')
