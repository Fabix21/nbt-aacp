"""Private in-process lwIP loopback. No OS network adapter is attached."""
import os,sys
from concurrent.futures import ThreadPoolExecutor
from build import here,work,cp,run,out
sys.path.insert(0,str(here.parent/'scripts'))
os.environ.setdefault('NBT_QNX650','E:/QNX650')
import build_qnx as sdk

def objects(clean=False):
    sdk.use_toolchain()
    cc=sdk.tool('qcc')
    folder=out/'loop'
    folder.mkdir(exist_ok=True)
    opts=(cp/'lwip_port/lwipopts.h').read_text()
    for flag in ['LWIP_NETIF_LOOPBACK','LWIP_HAVE_LOOPIF','LWIP_SINGLE_NETIF']:
        old=int(flag=='LWIP_SINGLE_NETIF')
        orig=f'#define {flag} {old}'
        assert orig in opts
        opts=opts.replace(orig,f'#define {flag} {1-old}')
    target=folder/'lwipopts.h'
    if not target.exists() or target.read_text()!=opts:
        target.write_text(opts)
        clean=True
    inc=[folder,cp,cp/'lwip_port',work/'lwip/src/include']
    def build(src):
        o=folder/(src.stem+'.o')
        if clean or not o.exists() or src.stat().st_mtime>o.stat().st_mtime:
            run(cc,*sdk.CC,'-Wc,-std=gnu99','-O2','-w',*['-I'+i.as_posix() for i in inc],
                '-c',src,'-o',o,cwd=folder)
        return o
    files=[work/'lwip/src'/n for n in sdk.LWIP]+[cp/'lwip_port/sys_arch.c',cp/'cp_net_lwip.c']
    with ThreadPoolExecutor(max_workers=4) as pool:
        return list(pool.map(build,files))
if __name__=='__main__':print('loopback objects:',len(objects(True)))
