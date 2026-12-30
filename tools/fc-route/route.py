"""ENET comparison for 00FC. No installation, coding or playback commands."""
import base64
import getpass
import hashlib
import re
import secrets
import struct
import sys
import time
from datetime import datetime
from pathlib import Path
import paramiko

ENV = 'PATH=/boot/bin:/bin:/usr/bin:/opt/sys/bin:$PATH; export PATH; '
# Do not retain free text from slog (track names, phone identifiers, etc.).
EVENT = re.compile(r'\b(requestSourceInit|responseSourceInit|requestSinkInit2|responseSinkInit2|'
                   r'requestSpcConnect|responseSpcConnect|SourceDestroy|socketCfg|'
                   r'SourceActivity|SendEQ Info|OnAllocate|NewTRF|a2i_server_setFormatDevctl|'
                   r'Assigned AudioID|SourceChanAssignment|SyncDataInfo|SourceInit|SinkInit|'
                   r'requestReserveMmeZone|SourceAllocatePending|dev_signalpath_configurator)\b',re.I)
FIELD = re.compile(r'\b(sourceNr|source|srcNr|Src|srcID|sinkNr|sink|zone|bandwidth|BW|ID|IN|OUT|'
                   r'netID|subNetID|ch_desc|channels|status|CC|NewTRF|MemId|InstId|ShmW|ShmR|'
                   r'SourceType|forceMultiChannel|sourceAudioType|AudioID|ActiveSrc|deviceID|activity)'
                   r'\s*[:=([ ]+\s*(0x[0-9a-f]{1,8}|\d{1,8})\b',re.I)
STAMP = re.compile(r'\b\d\d:\d\d:\d\d(?:\.\d{1,6})?\b')
STATE = ('cd /fs/ram3 && for k in nbt-aa-source nbt-aa-auxsource; do '
         'echo "$k"; cat "$k" 2>/dev/null; echo; done; '
         'for k in nbt-aa-out-open nbt-aa-fc-playing; do if test -f "$k"; then echo "$k"; fi; done')
PCM = ('for f in $(ls -t /fs/ram3/nbt-aa-native/carplay-*.log '
       '/var/opt/hmi/data/rw/NbtAndroidAutoRT/logs/carplay-*.log 2>/dev/null); do '
       'grep -F "pcm index=" "$f" 2>/dev/null | tail -1; break; done')
PCM_RE = re.compile(r'pcm index=\d+ codec=(?:APAC|AAC) channels=\d+ rate=\d+ apac6=\d+ apac8=\d+ aac=\d+ active=0x[\da-f]+',re.I)

def events(raw):
    for line in raw.splitlines():
        m = EVENT.search(line)
        if not m:
            continue
        stamp = STAMP.search(line)
        fields = ['%s=%s' % item for item in FIELD.findall(line)]
        yield ' '.join([(stamp[0] if stamp else '?'), m[0]] + fields[:16])

def delta(old, new):
    # Avoid assigning a stale ring buffer to the current step.
    for n in range(min(len(old),len(new)),0,-1):
        if old[-n:] == new[:n]:
            return ('DELTA' if n >= 2 else 'WEAK_OVERLAP'), new[n:]
    return 'CONTEXT_ONLY', new[-30:]

def counters(ssh):
    rc,b = run(ssh, 'dd if=/dev/shmem/nbt-cp-fc141 bs=60 count=1 2>/dev/null')
    return struct.unpack('<15I',b) if not rc and len(b)==60 else None

def activity(a,b):
    if not a or not b:
        return 'FC141 counters unavailable'
    if a[0]<2 or not a[2] or a[:3]!=b[:3] or a[5] or b[5] or b[3]<=a[3] or b[4]<=a[4]:
        return 'FC141 no stable interval'
    # fc_prepare only updates per-channel masks during a separate, active layout trial.
    # Zero increments in passive mode reveal nothing about the energy in each channel.
    return f'FC141 gen={b[1]} fmt={b[2]} blocks={b[4]-a[4]} rendered_ms={a[3]}..{b[3]}'

def run(ssh, command, upload=None, limit=8388608):
    ch = ssh.get_transport().open_session(timeout=10)
    try:
        ch.settimeout(12)
        ch.exec_command(ENV + command)
        if upload:
            ch.sendall(upload)
        ch.shutdown_write()
        data = bytearray()
        while True:
            part = ch.recv(32768)
            if not part:
                break
            data.extend(part)
            if len(data)>limit:
                raise RuntimeError('Za duza odpowiedz ENET')
        return ch.recv_exit_status(), bytes(data)
    finally:
        ch.close()

def context(ssh, history, log):
    for name, command in [('ARM','on -f hu-jacinto sloginfo'), ('INTEL','sloginfo')]:
        try:
            rc,b = run(ssh, command+' 2>/dev/null')
        except (TimeoutError, RuntimeError):
            log(name+' TIMEOUT_OR_LIMIT')
            continue
        if rc:
            log(f'{name} unavailable rc={rc}')
            continue
        new = list(events(b.decode('latin1')))
        kind,extra = delta(history.get(name,[]),new)
        history[name] = new
        log(f'{name} {kind} matches={len(new)} extra={len(extra)}')
        for s in extra[-60:]:
            log(name+' '+s)
    state = run(ssh,STATE)[1].decode('latin1')
    for key in ['nbt-aa-source','nbt-aa-auxsource']:
        match = re.search(key+r'\s+([0-9A-Fa-f]{2,4}|none)\b',state)
        log(key+'='+(match[1] if match else '?'))
    log('output_open='+str('nbt-aa-out-open' in state))
    log('fc_playing='+str('nbt-aa-fc-playing' in state))
    m = PCM_RE.search(run(ssh,PCM)[1].decode('latin1'))
    prev=history.get('pcm')
    history['pcm']=m[0] if m else None
    change='changed' if prev and m and prev!=m[0] else 'unverified'
    log('CP tail '+change+' (cumulative) '+(m[0] if m else 'unavailable'))

class Probe:
    def __init__(self, ssh, binary, log):
        self.ssh,self.binary,self.log = ssh,binary,log
        self.ch = None
        self.pending = b''
        self.dir = '/fs/ram3/fc-route-'+secrets.token_hex(8)
        self.created = False

    def start(self):
        d = self.dir
        if run(self.ssh, f'umask 077; mkdir {d}')[0]:
            raise RuntimeError('Nie mozna utworzyc katalogu w RAM')
        self.created = True
        if run(self.ssh, f'umask 077; cat > {d}/probe', self.binary)[0] or run(self.ssh,f'cat {d}/probe') != (0,self.binary):
            raise RuntimeError('Nie zgadza sie kopia sondy w RAM')
        self.ch = self.ssh.get_transport().open_session(timeout=10)
        self.ch.settimeout(15)
        self.ch.exec_command(ENV + f'cd {d} && chmod 700 probe && LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./probe')
        if 'FC LINK device=0000' in self.read_until('FC READY'):
            print('Brak polaczenia z MOST. Nadal zbieram rejestr i logi audio.')

    def read_until(self, marker):
        deadline = time.monotonic()+14
        rows=[]
        while time.monotonic()<deadline:
            if b'\n' not in self.pending:
                b = self.ch.recv(4096)
                if not b:
                    raise RuntimeError('Sonda nie uruchomila sie lub zakonczono sesje MOST')
                self.pending += b
                if len(self.pending)>65536:
                    raise RuntimeError('Nieprawidlowa odpowiedz sondy')
                continue
            raw,self.pending = self.pending.split(b'\n',1)
            line = raw.decode('ascii','replace').strip()
            if line.startswith('FC '):
                self.log(line)
                rows.append(line)
            if line == marker:
                return rows
        raise RuntimeError('Przekroczony czas sondy')

    def sample(self,n):
        self.ch.sendall(b'\n')
        rows=self.read_until('FC END n='+str(n))
        return summarize(rows,n)

    def close(self):
        try:
            if self.ch and not self.ch.closed:
                try:
                    self.ch.shutdown_write()
                finally:
                    self.ch.close()
        finally:
            if self.created:
                rc,_ = run(self.ssh, f'rm -f {self.dir}/probe && rmdir {self.dir}')
                self.log('RAM cleanup rc='+str(rc))
                if rc:
                    print('Plik sondy moze pozostac w RAM do restartu.')

def summarize(rows,n):
    begin=next((i for i,line in enumerate(rows) if line.startswith('FC BEGIN n='+str(n)+' ')),None)
    if begin is None:
        raise RuntimeError('Brak poczatku pomiaru')
    current=rows[begin:]
    props=[m[1] for l in current if l.startswith('FC EQ ') and 'own=1 ' in l
           if (m:=re.search(r'channels=([A-F0-9]{2})\b',l))]
    control=any(l.startswith('FC PLAYER ') and 'own=1 ' in l for l in current)
    return current[0].split(' n=')[1]+' PLAYER='+str(int(control))+' EQ='+(','.join(props) or '?')

class VerifyKey(paramiko.MissingHostKeyPolicy):
    def missing_host_key(self,client,hostname,key):
        fp=base64.b64encode(hashlib.sha256(key.asbytes()).digest()).decode().rstrip('=')
        print(f'Klucz {hostname} {key.get_name()} SHA256:{fp}')
        if input('Porownaj klucz z NBT. Potwierdz wpisujac TAK: ').strip().upper()!='TAK':
            raise RuntimeError('Klucz niepotwierdzony')

def main():
    binary=Path(__file__).with_name('fc_route').read_bytes()
    if not binary.startswith(b'\x7fELF\x01\x01') or b'FC EQ t=' not in binary:
        raise RuntimeError('Brak wlasciwej sondy')
    print('NBT F32 | 00FC | Na postoju. Sonda dziala w RAM. Nie zmienia kodowania ani ustawien.')
    print('Uzyj tego samego testu Ls w CarPlay. Zostaw stala glosnosc i Logic7. Nie wyciszaj BMW.')
    print('Zacznij np. na radiu. Z wyborem Kolekcji muzyki poczekaj na krok A.')
    host=input('IP NBT [169.254.199.99]: ').strip() or '169.254.199.99'
    port=int(input('Port SSH [22]: ').strip() or '22')
    user=input('Uzytkownik [root]: ').strip() or 'root'
    folder=Path.home()/'NBT-Logi'
    folder.mkdir(exist_ok=True)
    file=folder/datetime.now().strftime('FC-Route-%Y%m%d-%H%M%S-%f.txt')
    print('Raport:',file)
    with file.open('x',encoding='utf-8') as out, paramiko.SSHClient() as ssh:
        def log(line):
            print(datetime.now().isoformat(timespec='milliseconds'),line,file=out,flush=True)
        log('FC route v1 / SHA256 '+hashlib.sha256(binary).hexdigest())
        ssh.load_system_host_keys()
        ssh.set_missing_host_key_policy(VerifyKey())
        ssh.connect(host,port=port,username=user,password=getpass.getpass('Haslo SSH: '),
                    look_for_keys=False,allow_agent=False,timeout=10,banner_timeout=10,auth_timeout=15)
        probe=Probe(ssh,binary,log)
        history={}
        try:
            log('BASELINE before opening Music Collection')
            context(ssh,history,log)
            probe.start()
            for n,(label,prompt) in enumerate([
                ('A','Teraz wybierz Kolekcje muzyki i utwor 2.0 (lub pusta kolekcje). W CarPlay wlacz test Ls.'),
                ('B','W BMW wybierz 5.1. Wroc do CarPlay i odtworz ten sam Ls.'),
                ('A2','W BMW wroc do 2.0. W CarPlay odtworz ten sam Ls.')],1):
                print(f'\n{label}. {prompt}')
                print('Nie spiesz sie. ENTER gdy trwa test, K konczy. Limit calej sesji 8 minut.')
                if input('> ').strip().lower()=='k':
                    break
                log('TRANSITION to '+label+' until FC BEGIN (use probe t for passive events)')
                before=counters(ssh)
                result=probe.sample(n)
                time.sleep(0.5)
                live=activity(before,counters(ssh))
                log(live)
                print(live)
                log('SAMPLE '+result)
                print(result)
                context(ssh,history,log)
                heard=input('Co slychac? L = tylko lewy tyl, 0 = cisza, I = inaczej, ? = nie wiem: ').strip().upper()
                log('HEARD '+(heard if heard in ('L','0','I') else '?'))
                if n==1:
                    start=input('Start w BMW: 2 = stereo, P = pusta kolekcja, ? = inne: ').strip().upper()
                    log('BASE '+(start if start in ('2','P') else '?'))
        finally:
            probe.close()
    print('Gotowe. Przekaz prywatnie raport:',file)

if __name__=='__main__':
    try:
        main()
    except Exception as exc:
        print('Blad:',type(exc).__name__,str(exc))
        sys.exit(1)
