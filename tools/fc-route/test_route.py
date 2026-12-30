import unittest
import contextlib
import io
from unittest.mock import patch
from pathlib import Path
from tempfile import TemporaryDirectory
import route

class TestRoute(unittest.TestCase):
    def test_numeric_fields_only(self):
        raw = ('Jan 01 00:01:02 router.CRoutingServer.requestSourceInit( sourceNr= 0x02, netID= 0x00, '
               'subNetID= 0x10, bandwidth= 12, ch_desc= 0x06, add_data= private )\n'
               '00:02:03 SendEQ Info Src[2], Channels[0x0D] phone\n'
               '00:03:04 a2i_server_getdata: NewTRF:0xc00800 (CC:0xc00000)\nsecret\n')
        self.assertEqual(list(route.events(raw)), [
            '00:01:02 requestSourceInit sourceNr=0x02 netID=0x00 subNetID=0x10 bandwidth=12 ch_desc=0x06',
            '00:02:03 SendEQ Info Src=2 Channels=0x0D',
            '00:03:04 NewTRF NewTRF=0xc00800 CC=0xc00000'])

    def test_stale(self):
        self.assertEqual(route.delta(['a','b','c'],['b','c','d']), ('DELTA',['d']))
        self.assertEqual(route.delta(['a'],['b']), ('CONTEXT_ONLY',['b']))
        self.assertEqual(route.delta(['a'],['a']), ('WEAK_OVERLAP',[]))
        a=[10,1,65,123,4,0]+[0]*9
        b=[10,1,65,456,24,0]+[0,0,0,18,0,0]+[0]*3
        self.assertEqual('FC141 gen=1 fmt=65 blocks=20 rendered_ms=123..456',route.activity(a,b))
        b[9]=0
        self.assertNotIn('Ls',route.activity(a,b))
        self.assertIn('no stable',route.activity(a,a))
        b[1]+=1
        self.assertIn('no stable',route.activity(a,b))
        self.assertIn('unavailable',route.activity(None,b))

    def test_stream(self):
        class Fake:
            data = iter([b'FC READY\nFC EQ t=100 own=1 channels=02\nFC BE',
                         b'GIN n=1 addr=2046 registry=1 reg=12\nFC PLAYER t=120 own=1 state=00\n'
                         b'FC EQ t=130 own=0 channels=0D\nFC END n=1\nFC BEGIN n=2 addr=2046 registry=1 reg=12\n',
                         b'FC EQ t=200 own=1 slot=2 channels=0D rate=0000\nFC END n=2\n'])
            def recv(self,n):
                return next(self.data)
            def sendall(self,b):
                assert b==b'\n'
        p=route.Probe(None,b'',lambda line:None)
        p.ch=Fake()
        p.read_until('FC READY')
        self.assertIn('PLAYER=1 EQ=?',p.sample(1))
        self.assertIn('PLAYER=0 EQ=0D',p.sample(2))

    def test_failed_transfer(self):
        p=route.Probe(None,b'ELF',lambda line:None)
        with patch.object(route,'run',side_effect=[(0,b''),(0,b''),(0,b'bad'),(0,b'')]) as run:
            with self.assertRaises(RuntimeError):
                p.start()
            p.close()
            self.assertTrue(run.call_args.args[1].startswith('rm -f '+p.dir+'/probe && rmdir '+p.dir))

    def test_three_samples(self):
        blob=b'\x7fELF\x01\x01FC EQ t='
        def fake_run(ssh,cmd,upload=None):
            if cmd.startswith('cat /fs/ram3/fc-route-'):
                return 0,blob
            if cmd==route.STATE:
                return 0,b'nbt-aa-source\n00fc\nnbt-aa-auxsource\n00fc\nnbt-aa-out-open\n'
            return 0,b''
        frames=[b'FC LINK device=2068\nFC READY\n']
        for n,ch in enumerate(('02','0D','02'),1):
            frames.append((f'FC BEGIN n={n} addr=2046 registry=1 reg=12\n'
                           f'FC EQ t=120 own=1 slot=2 channels={ch} rate=0000\nFC END n={n}\n').encode())
        with TemporaryDirectory() as d, patch.object(route.Path,'home',return_value=Path(d)), \
                patch.object(route.Path,'read_bytes',return_value=blob), patch.object(route,'run',side_effect=fake_run), \
                patch.object(route.paramiko,'SSHClient') as client, patch.object(route.time,'sleep'), \
                patch.object(route.getpass,'getpass',return_value='private'), contextlib.redirect_stdout(io.StringIO()), \
                patch('builtins.input',side_effect=['','','','','0','2','','L','','0']):
            ssh=client.return_value.__enter__.return_value
            ch=ssh.get_transport.return_value.open_session.return_value
            ch.closed=False
            ch.recv.side_effect=frames
            route.main()
            report=next(Path(d).rglob('FC-Route-*.txt')).read_text(encoding='utf-8')
            self.assertEqual(ch.sendall.call_count,3)
            self.assertEqual(report.count('SAMPLE '),3)
            self.assertEqual(report.count('EQ=02'),2)
            self.assertEqual(report.count('EQ=0D'),1)
            self.assertEqual(report.count('nbt-aa-source=00fc'),4)
            self.assertIn('RAM cleanup rc=0',report)
            self.assertNotIn('private',report)

if __name__=='__main__':
    unittest.main()
