"""Build the real USB CarPlay application for a local diagnostic run. No deployment."""
import os,sys,hashlib,subprocess
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import build as b
from build import here,work,cp,lib,decoder,audio,cc,run
sys.path.insert(0,str(here.parent/'scripts'))
os.environ.setdefault('NBT_QNX650','E:/QNX650')
import build_qnx as sdk
sdk.use_toolchain()
compiler=sdk.tool('qcc')
layout_flags=['-DCP103_LAYOUT_TRIAL'] if os.environ.get('NBT_FC_LAYOUT_TRIAL')=='1' else []
auto_eq=os.environ.get('NBT_FC_AUTO_EQ')=='1'
if auto_eq and layout_flags: raise SystemExit('Choose either automatic EQ or the manual register trial')
eq_flags=['-DCP103_AUTO_EQ'] if auto_eq else []
dest=(here.parent/'fc-diag') if len(sys.argv)==1 else Path(sys.argv[1]).resolve()
dest.mkdir(exist_ok=True)
b.out=folder=here/'out'/'fc'
folder.mkdir(exist_ok=True)
inc=[cp,cp/'lwip_port',work/'lwip/src/include',work/'monocypher/src',work/'monocypher/src/optional',
     work/'opus/include',work/'faad2/include',work/'mbedtls-3.6.7/include']
def app(name):
    src=cp/(name+'.c') if name!='sys_arch' else cp/'lwip_port/sys_arch.c'
    obj=folder/('cp-'+src.stem+'.o')
    alt=['-DCP_ALT','-I'+(work/'ffmpeg-lib/include').as_posix(),'-I'+(work/'ffmpeg').as_posix()] if name=='cp_alt' else []
    run(compiler,*sdk.CC,'-O2','-Wc,-std=gnu99','-DCP103_FC_DIAG',*layout_flags,*eq_flags,*alt,
        *['-I'+i.as_posix() for i in inc],'-c',src,'-o',obj,cwd=folder)
    return obj
assert (cp/'lwip_port/lwipopts.h').read_bytes()==(work/'src/carplay/lwip_port/lwipopts.h').read_bytes()
with ThreadPoolExecutor(max_workers=4) as pool:
    objs=list(pool.map(app,sdk.CARPLAY))
    objs+=list(pool.map(cc,[cp/'cp103.c',cp/'cp103_session.c',audio/'apac_bridge.cpp',audio/'apap_crypto.c',
        audio/'apap_lifecycle.c',*sorted((decoder/'src').glob('*.cpp'))]))
objs+=sorted('carplay-obj/'+p.name for p in (work/'carplay-obj').glob('*.o') if not p.name.startswith('cp-'))
libs=['ffmpeg-lib/libavcodec.a','ffmpeg-lib/libavutil.a']
libs.extend('mbedtls-3.6.7/library/lib'+n+'.a' for n in ('mbedtls','mbedx509','mbedcrypto'))
elf=folder/'nbt_carplay'
run(compiler,*sdk.CC,*objs,*libs,lib/'libclang_rt.builtins.a','-lusbdi','-lsocket','-lm','-o',elf,cwd=work)
symbols=subprocess.check_output([sdk.tool('ntox86-nm'),str(elf)])
for name in (b'main',b'cp103_start_receiver',b'cp103_decode_next',b'airplay_buffered_output',b'net_tcp_listen'):
    assert b' '+name+b'\n' in symbols.replace(b'\r',b''),name
for name in (b'cp103_replay',b'mock_begin',b'replay_a2i',b'cp103_test_pcm',b'airplay_replay_init'):
    assert name not in symbols,name
target=dest/'nbt_carplay'
run(sdk.tool('ntox86-strip'),'-o',target,elf)
data=target.read_bytes()
assert data[:5]==b'\x7fELF\x01' and data[18:20]==b'\x03\x00' and b'[CP103] build=FC1' in data
assert b'--cp103-replay' not in data and b'[CP103] pcm index=' in data
for marker in (b'--fc-layout-test', b'--fc-layout-refresh', b'/dev/sysregs/AUDIO_CHANNEL_0'):
    assert (marker in data)==bool(layout_flags),marker
digest=hashlib.sha256(data).hexdigest()
assert (b'revision=0143 layout=auto-c2a' in data)==auto_eq
assert (b'/nbt-fc143-apac' in data)==auto_eq
(dest/'SHA256.txt').write_text(digest+'  nbt_carplay\n')
print(target,len(data),digest)
