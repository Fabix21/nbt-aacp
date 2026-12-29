"""Private offline QNX cross-build. Only writes under cp103/offline/out."""
from pathlib import Path
import subprocess as sp,sys,runpy,os,importlib.util
here=Path(__file__).resolve().parent
cp=here.parent/'src/carplay'
root=Path(os.environ.get('NBT_REPO_ROOT', here.parent))
tools=Path(os.environ.get('NBT_TOOLCHAIN', root.parent/'toolchains/nbt-toolchain-1.6.0'))
q=tools/'i686-nbt/qnx'
lib=q/'lib'
ref=Path(os.environ.get('NBT_APAC_REF', root/'references/mib2q-apac'))
decoder=ref/'apac_decoder'
audio=ref/'hook/audio'
cache=Path(os.environ.get('NBT_DEPS_CACHE', root.parent/'nbt-aacp/build/qnx-build-20261226T221003'))
work=cache/'work'
mono=work/'monocypher/src'
out=here/'out'
out.mkdir(exist_ok=True)
def run(*args,**kw):
    sp.run(list(map(str,args)),check=True,**kw)
def cc(src,flags=()):
    obj=out/(src.stem+'.o')
    cpp=src.suffix=='.cpp'
    lang=['-std=c++11','-fno-exceptions','-fno-rtti','-D_NO_CPP_INLINES','-isystem',q/'cxx/include/c++/v1'] if cpp else ['-std=gnu11']
    run(tools/'bin'/('clang++.exe' if cpp else 'clang.exe'),'--target=i686-none-elf','-march=bonnell',
        '-mno-movbe','-mno-ssse3','-mno-sse4.1','-mno-sse4.2','-mno-avx','-mno-avx2',
        '-Xclang','-fwchar-type=int','-Xclang','-fno-signed-wchar','-fPIC','-Wa,-mrelax-relocations=no','-femulated-tls',
        '-D__QNXNTO__','-D__QNX__','-D__unix__','-D__unix','-D__ELF__','-D__X86__','-D__LITTLEENDIAN__',
        '-D_QNX_SOURCE','-D_LIBCPP_HAS_NO_C11_ALIGNED_ALLOC','-nostdlibinc',*lang,
        '-isystem',q/'include','-I',decoder/'include','-I',audio,'-I',mono,'-I',here,'-I',work/'faad2/include','-I',cp,
        '-O2','-Wall','-Wextra','-Werror',*flags,'-c',src,'-o',obj)
    return obj

def build():
    common=[cc(audio/'apac_bridge.cpp'),cc(audio/'apap_crypto.c'),cc(audio/'apap_lifecycle.c')]
    for src in sorted((decoder/'src').glob('*.cpp')):
        obj=out/(src.stem+'.o')
        if not obj.exists() or '--clean-build' in sys.argv or obj.stat().st_mtime<src.stat().st_mtime:
            cc(src)
        common.append(obj)
    test=[cc(cp/'cp103.c',['-DCP103_TEST']),cc(here/'replay.c',['-DCP103_TEST']),cc(mono/'monocypher.c'),cc(cp/'cp_bplist.c')]
    run(tools/'bin/ld.lld.exe','--no-rosegment','--disable-new-dtags','--hash-style=both','-z','norelro',
        '-z','max-page-size=4096','--image-base=0x08048000','--eh-frame-hdr','-e','_start','--gc-sections',
        '--build-id','-L',lib,lib/'crt1.o',lib/'eh-frame.ld',*test,*common,*sorted((work/'carplay-obj').glob('faad-*.o')),lib/'libnbtqnx.a','-lm','-lc',
        lib/'libclang_rt.builtins.a','-o',out/'cp103_replay')
    if '--embedded' in sys.argv:
        run(sys.executable,here/'link_carplay.py',*sys.argv[1:])
    if '--image' in sys.argv:
        spec=importlib.util.spec_from_file_location('image',root/'scripts/inject-apac-test-emulator.py')
        image=importlib.util.module_from_spec(spec)
        spec.loader.exec_module(image)
        image.OUT_DIR=out
        image.TEST=out/'cp103_replay'
        if '--embedded' in sys.argv:
            image.TEST=out/'nbt_carplay_replay'
            image.INSERT=image.INSERT.replace(b'/boot/test/frames.bin',b'--cp103-replay /boot/test/frames.bin')
        image.OUTPUT=out/'cp103.ifs'
        image.main()
if __name__=='__main__':build()
