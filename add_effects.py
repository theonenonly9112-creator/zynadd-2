# Adds Satana, ZynComp, StereoWide and ZynMultiComp as effect types 9-12.
# Run from the repository root. If any file is missing, the engine stays as it was.
import os, shutil, sys
files = ['Satana.h', 'Satana.cpp', 'ZynComp.h', 'ZynComp.cpp', 'StereoWide.h', 'StereoWide.cpp', 'ZynMultiComp.h',
         'SatanaCore.h', 'ZynCompDsp.h', 'StereoWidenCore.h', 'SatanaMatrix.inc']
missing = [f for f in files if not os.path.isfile(f)]
if missing:
    print('Extra effects skipped, missing:', ', '.join(missing))
    sys.exit(0)
fx = 'zynaddsubfx-3.0.3/src/Effects/'

def sub(path, old, new):
    text = open(path, encoding='utf-8', errors='surrogateescape', newline='').read()
    if text.count(old) != 1:
        sys.exit('add_effects: cannot find %r in %s' % (old, path))
    open(path, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(text.replace(old, new))

for f in files:
    shutil.copy(f, fx + f)
mgr = fx + 'EffectMgr.cpp'
sub(mgr, '#include "DynamicFilter.h"', '#include "DynamicFilter.h"\n#include "Satana.h"\n#include "ZynComp.h"\n'
         '#include "StereoWide.h"\n#define ZYNMULTICOMP_IMPLEMENTATION\n#include "ZynMultiComp.h"')
cases = ''.join('            case %d:\n                efx = memory.alloc<%s>(pars);\n                break;\n' % (n, c)
                for n, c in ((9, 'Satana'), (10, 'ZynComp'), (11, 'StereoWide'), (12, 'ZynMultiComp')))
sub(mgr, '            //put more effect here', cases + '            //put more effect here')
sub(mgr, 'EQ, DynFilter)', 'EQ, DynFilter, Satana, ZynComp, StereoWide, ZynMultiComp)')
sub(fx + 'CMakeLists.txt', 'Effects/DynamicFilter.cpp', 'Effects/DynamicFilter.cpp\n\tEffects/Satana.cpp\n\tEffects/ZynComp.cpp\n\tEffects/StereoWide.cpp')
print('Extra effects added: types 9-12')
