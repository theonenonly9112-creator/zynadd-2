# Adds Satana (9), ZynComp (10), StereoWide (11), ZynMultiComp (12), and Sympathetic (13).
# Run from the repository root. If any J23 file is missing, the engine stays as it was.
# Sympathetic (13) is added when Sympathetic.h, Sympathetic.cpp, CombFilterBank.h,
# CombFilterBank.cpp, and Value_Smoothing_Filter.h are all present.
# Note: Reverse (14) requires src/DSP/Reverter.h/.cpp and Sync from ZynFusion (not yet provided).
import os, shutil, sys

j23_files = [
    'Satana.h', 'Satana.cpp', 'ZynComp.h', 'ZynComp.cpp',
    'StereoWide.h', 'StereoWide.cpp', 'ZynMultiComp.h',
    'SatanaCore.h', 'ZynCompDsp.h', 'StereoWidenCore.h', 'SatanaMatrix.inc',
]
symp_files = ['Sympathetic.h', 'Sympathetic.cpp', 'CombFilterBank.h', 'CombFilterBank.cpp']
dsp_files = ['Value_Smoothing_Filter.h']

missing_j23 = [f for f in j23_files if not os.path.isfile(f)]
if missing_j23:
    print('Extra effects skipped, missing:', ', '.join(missing_j23))
    sys.exit(0)

add_symp = all(os.path.isfile(f) for f in symp_files + dsp_files)
if not add_symp:
    miss = [f for f in symp_files + dsp_files if not os.path.isfile(f)]
    print('Sympathetic skipped, missing:', ', '.join(miss))

fx = 'zynaddsubfx-3.0.3/src/Effects/'
dsp = 'zynaddsubfx-3.0.3/src/DSP/'

def sub(path, old, new):
    text = open(path, encoding='utf-8', errors='surrogateescape', newline='').read()
    if text.count(old) != 1:
        sys.exit('add_effects: cannot find %r in %s' % (old, path))
    open(path, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(text.replace(old, new))

for f in j23_files:
    shutil.copy(f, fx + f)
if add_symp:
    for f in symp_files:
        shutil.copy(f, fx + f)
    for f in dsp_files:
        shutil.copy(f, dsp + f)

mgr = fx + 'EffectMgr.cpp'
includes = (
    '#include "DynamicFilter.h"\n'
    '#include "Satana.h"\n'
    '#include "ZynComp.h"\n'
    '#include "StereoWide.h"\n'
    '#define ZYNMULTICOMP_IMPLEMENTATION\n'
    '#include "ZynMultiComp.h"'
)
if add_symp:
    includes += '\n#include "Sympathetic.h"'
sub(mgr, '#include "DynamicFilter.h"', includes)

entries = [
    (9, 'Satana'),
    (10, 'ZynComp'),
    (11, 'StereoWide'),
    (12, 'ZynMultiComp'),
]
if add_symp:
    entries.append((13, 'Sympathetic'))

cases = ''.join(
    '            case %d:\n                efx = memory.alloc<%s>(pars);\n                break;\n' % (n, c)
    for n, c in entries
)
sub(mgr, '            //put more effect here', cases + '            //put more effect here')

opts = 'EQ, DynFilter, Satana, ZynComp, StereoWide, ZynMultiComp'
if add_symp:
    opts += ', Sympathetic'
sub(mgr, 'EQ, DynFilter)', opts + ')')

cmake_add = (
    'Effects/DynamicFilter.cpp\n'
    '\tEffects/Satana.cpp\n'
    '\tEffects/ZynComp.cpp\n'
    '\tEffects/StereoWide.cpp'
)
if add_symp:
    cmake_add += '\n\tEffects/Sympathetic.cpp\n\tEffects/CombFilterBank.cpp'
sub(fx + 'CMakeLists.txt', 'Effects/DynamicFilter.cpp', cmake_add)

print('Extra effects added: types 9-%d' % (13 if add_symp else 12))
