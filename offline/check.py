"""Run headless QNX replay in a disposable local emulator image. No vehicle."""
import json,re,subprocess,sys,os
from pathlib import Path
from build import here,root,out
def check():
    subprocess.run([sys.executable,str(here/'build.py'),'--clean-build','--embedded','--image'],check=True)
    env=dict(os.environ,NBT_EMULATOR_IMAGE=str(out/'cp103.ifs'))
    run=subprocess.run(['py','-3',str(root/'scripts/run-nbt-emulator-tcg.py'),'--smoke-test','28','--native'],
                       env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=200)
    (out/'check-viewer.log').write_bytes(run.stdout)
    lines=run.stdout.decode('utf-8','replace')
    print(lines)
    run.check_returncode()
    folder=Path(json.loads(re.search(r'NBT_RUN_READY (\{.*\})',lines).group(1))['run_directory'])
    serial=(folder/'serial_com1.log').read_text(encoding='latin1')
    report='\n'.join(x for x in serial.splitlines() if 'CP103' in x or 'NBT_APAC_TEST' in x)
    print(report)
    (out/'last-check.log').write_text(report,encoding='utf8')
    required = ('CP103 source F3 disabled, 00FC negotiated OK','CP103 source 0123 (USB1) negotiated OK','CP103 SETRATE media-time anchor OK','[CP103] control mainBuffered=1 enabled=1','[CP103] info offered103=1 formats=65,23 dcx=1',
                'CP103 negotiated 65/23 (6ch, no 5.1.2 offer)','CP103 mainBufferedInfo DCXEnabled=1 OK','CP103 5.1.2 fold L,R,C,LFE,Ls,Rs,TFL,TFR -> 5.1 OK',
                'CP103 realtime stereo until buffered PCM OK','CP103 Unix anchor and 1 GHz media scale render exact PCM',
                '[CP103] setup accepted type=103 index=65','[CP103] tcp connected','[CP103] first packet accepted',
                '[CP103] pcm index=65 codec=APAC channels=6','[CP103] pcm index=23 codec=AAC channels=2',
                '[CP103] end packets=64', 'CP103 A2I AAC reopen 768', 'CP103 background AAC 64','CP103 UDP ::1','CP103 NTP token','CP103 background TCP','CP103 Siri, navigation','CP103 A2I 23 x 4096 B', 'CP103 A2I isolated PCM 6/6', 'CP103 A2I 0123/0122/00FC/0027', 'CP103 RTSP /info stereo preserved',
                'CP103 RTSP stale IDs', 'CP103 RTSP selective TEARDOWN, reopen AAC, full reset OK',
                'CP103 BMW A/B 12/12', 'CP103 TCP AAC -> APAC -> AAC',
                'CP103 range flush, full flush, EOF OK', 'CP103 render while producer lock held OK',
                'CP103 FC141 direct and A2I guards, cleanup and expiry OK',
                ('CP103 FC143 APAC monitor and close OK' if os.environ.get('NBT_FC_AUTO_EQ')=='1'
                 else 'CP103 FC141 mapped APAC output, A2I flags and close OK'),
                'CP103 diagnostic late/empty/rendered counters OK', 'CP103 empty extension after flush, then APAC PCM OK',
                'CP103 staging maximum 941 frames OK', 'CP103 concurrent producer render flush OK', 'CP103 PASS', 'NBT_APAC_TEST_DONE')
    if os.environ.get('NBT_FC_AUTO_EQ')=='1':
        required+=('CP103 F3 opt-in negotiated and isolated PCM 6/6 OK',)
    if 'CP103 FAIL' in report or any(marker not in report for marker in required):
        raise SystemExit('QNX replay did not pass')
    (here/'embedded-qnx.log').write_text(report+'\n',encoding='utf8')
if __name__=='__main__':check()
