"""Link the offline-only CarPlay variant using the prebuilt SDK dependencies.
Do not install: its main() unconditionally rejects normal startup."""
import os,sys,subprocess
from build import out,cp,here,work,cache,lib,run,cc,decoder,audio
sys.path.insert(0,str(here.parent/'scripts'))
os.environ.setdefault('NBT_QNX650','E:/QNX650')
import build_qnx
build_qnx.use_toolchain()
compiler=build_qnx.tool('qcc')
inc=[cp,cp/'lwip_port',work/'lwip/src/include',work/'monocypher/src',work/'monocypher/src/optional',
     work/'opus/include',work/'faad2/include',work/'mbedtls-3.6.7/include']
eq_flags=['-DCP103_AUTO_EQ'] if os.environ.get('NBT_FC_AUTO_EQ')=='1' else []
obj=out/'nbt_carplay_offline.o'
run(compiler,*build_qnx.CC,'-O2','-Wall','-Wextra','-Wc,-std=gnu99','-DCP103_OFFLINE',*eq_flags,'-Wc,-ffunction-sections',
    *['-I'+i.as_posix() for i in inc],'-c',cp/'nbt_carplay.c','-o',obj,cwd=out)
replay=cc(here/'replay.c',['-DCP103_TEST','-DCP103_EMBEDDED'])
from loop import objects as loop_objects
net=loop_objects('--clean-build' in sys.argv)
extra=[cc(cp/'cp103_session.c',['-DCP103_TEST']),out/'apap_lifecycle.o',out/'cp103.o',out/'apac_bridge.o',out/'apap_crypto.o',replay,obj]
extra.extend(out/(p.stem+'.o') for p in sorted((decoder/'src').glob('*.cpp')))
objects=sorted('carplay-obj/'+p.name for p in (work/'carplay-obj').glob('*.o') if p.name not in ('cp-nbt_carplay.o','cp-cp_airplay.o','cp-cp_audio.o'))
for p in (work/'src/carplay').glob('*.c'):
    if p.name.startswith('test_'):
        continue
    if p.name not in ('nbt_carplay.c','cp_airplay.c','cp_audio.c') and (cp/p.name).read_bytes()!=p.read_bytes():
        raise ValueError('stale object for '+p.name)
mix=out/'audio103.o'
layout='-DCP103_AUTO_EQ' if os.environ.get('NBT_FC_AUTO_EQ')=='1' else '-DCP103_LAYOUT_TRIAL'
run(compiler,*build_qnx.CC,'-O2','-Wc,-std=gnu99','-DCP103_OFFLINE',layout,'-Wc,-ffunction-sections',
    *['-I'+i.as_posix() for i in inc],'-c',cp/'cp_audio.c','-o',mix,cwd=out)
extra.append(mix)
def airplay(fixture):
    dest=out/('fixture.o' if fixture else 'airplay.o')
    flags=['-DCP103_FIXTURE'] if fixture else []
    run(compiler,*build_qnx.CC,'-O2','-Wc,-std=gnu99','-DCP103_OFFLINE',*eq_flags,'-Wc,-ffunction-sections',
        *flags,*['-I'+i.as_posix() for i in inc],'-c',cp/'cp_airplay.c','-o',dest,cwd=out)
    return dest
libs=['ffmpeg-lib/libavcodec.a','ffmpeg-lib/libavutil.a']
libs.extend('mbedtls-3.6.7/library/lib'+n+'.a' for n in ('mbedtls','mbedx509','mbedcrypto'))
loop_names={p.name for p in net} | {'cp-sys_arch.o','cp-cp_net_lwip.o'}
objects=[n for n in objects if n.split('/')[-1] not in loop_names]
run(compiler,*build_qnx.CC,*objects,*net,airplay(False),*extra,*libs,lib/'libclang_rt.builtins.a','-lusbdi','-lsocket','-lm',
    '-o',out/'nbt_carplay_offline',cwd=work)
# Minimal link of the same offline main for the emulator's size-limited startup image.
run(compiler,*build_qnx.CC,'-Wl,--gc-sections','carplay-obj/cp-cp_bplist.o','carplay-obj/monocypher.o',
    airplay(True),cc(here/'loop_sleep.c'),*net,*sorted((work/'carplay-obj').glob('faad-*.o')),*extra,lib/'libclang_rt.builtins.a','-lm','-o',out/'nbt_carplay_replay',cwd=work)
