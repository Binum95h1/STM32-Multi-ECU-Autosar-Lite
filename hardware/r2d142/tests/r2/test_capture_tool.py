"""Run real capture script with fake serial/time; never access a COM device."""
from pathlib import Path
from types import SimpleNamespace
import contextlib,io,json,runpy,sys,tempfile,time

def run():
    n=0;script=Path(__file__).resolve().parents[2]/'tools/capture_serial.py'
    for scenario in ('complete','tail_timeout','disconnect','open_failure','sidecar_exists','nan','negative'):
        clock=[0.0]
        def now():clock[0]+=.01;return clock[0]
        class Fake:
            def __init__(self,*a,**kw):
                self.first=True
                if scenario=='open_failure':raise OSError('fake unavailable port')
            def __enter__(self):return self
            def __exit__(self,*a):return False
            def read(self,size):
                if self.first:self.first=False;return b'RAW\x00FRAGMENT'
                if scenario=='disconnect':raise OSError('fake disconnected')
                return b'\n' if scenario=='complete' else b''
        with tempfile.TemporaryDirectory() as d:
            out=Path(d)/'capture.log';meta=out.with_suffix('.log.capture.json')
            if scenario=='sidecar_exists':meta.write_bytes(b'KEEP')
            oldargv=sys.argv;oldmod=sys.modules.get('serial');oldtime=time.monotonic
            try:
                duration='nan' if scenario=='nan' else '-1' if scenario=='negative' else '0.015'
                sys.argv=[str(script),'--port','FAKE','--seconds',duration,'--out',str(out)]
                sys.modules['serial']=SimpleNamespace(Serial=Fake);time.monotonic=now
                with contextlib.redirect_stdout(io.StringIO()):
                    try:runpy.run_path(str(script),run_name='__main__')
                    except SystemExit as e:code=e.code
            finally:
                sys.argv=oldargv;time.monotonic=oldtime
                if oldmod is None:sys.modules.pop('serial',None)
                else:sys.modules['serial']=oldmod
            if scenario in ('sidecar_exists','nan','negative'):
                assert code and not out.exists()
                if scenario=='sidecar_exists':assert meta.read_bytes()==b'KEEP'
            else:
                expected=b'' if scenario=='open_failure' else b'RAW\x00FRAGMENT'+(b'\n' if scenario=='complete' else b'')
                assert out.read_bytes()==expected
                report=json.loads(meta.read_text())
                assert report['tail_complete']==(scenario in ('complete','open_failure'))
                assert report['bytes']==len(expected)
                complete=scenario in ('complete','tail_timeout')
                assert report['status']==('CAPTURE_COMPLETE' if complete else 'CAPTURE_INCOMPLETE')
                assert (code==0)==complete
                if not complete:assert report['error']
            n+=1
    print('CAPTURE_FAKE_SERIAL_PASS='+str(n))
    return {'status':'PASS','groups':n,'scope':'Real helper with fake serial/clock. Raw corrupt bytes, disconnect evidence, file guards and duration validation. No COM access.'}
if __name__=='__main__':run()
