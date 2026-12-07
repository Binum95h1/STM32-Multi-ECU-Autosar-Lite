"""Capture unchanged UART bytes plus completion/error evidence; leave PuTTY closed."""
import argparse,hashlib,json,math,time
from pathlib import Path

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',required=True);p.add_argument('--seconds',type=float,default=600);p.add_argument('--out',required=True)
    a=p.parse_args()
    if not math.isfinite(a.seconds) or a.seconds<=0:raise SystemExit('seconds must be finite and positive')
    try:import serial
    except ImportError:raise SystemExit('Optional dependency missing: py -3 -m pip install pyserial')
    out=Path(a.out);meta=out.with_suffix(out.suffix+'.capture.json')
    out.parent.mkdir(parents=True,exist_ok=True)
    if out.exists() or meta.exists():raise SystemExit('Output or sidecar exists; choose another name to preserve raw evidence')
    chunks=0;last_byte=b'';start=None;elapsed=0.0;error=None;completed=False
    # Reserve both files before opening the device. Never overwrite prior evidence.
    with out.open('xb') as f,meta.open('x',encoding='utf-8') as mf:
        try:
            with serial.Serial(a.port,115200,timeout=0.2) as s:
                start=time.monotonic()
                print('CAPTURE_RUNNING; reset selected MCU once now if a full boot capture is required.',flush=True)
                while time.monotonic()-start<a.seconds:
                    b=s.read(4096)
                    if b:f.write(b);chunks+=1;last_byte=b[-1:]
                # Finish the in-flight line, bounded. Preserve corrupt fragments too.
                close_deadline=time.monotonic()+0.5
                while last_byte and last_byte!=b'\n' and time.monotonic()<close_deadline:
                    b=s.read(1)
                    if b:f.write(b);chunks+=1;last_byte=b[-1:]
                completed=True
        except (Exception,KeyboardInterrupt) as exc:
            error=type(exc).__name__+': '+str(exc)
        finally:
            if start is not None:elapsed=time.monotonic()-start
            f.flush()
            report={'status':'CAPTURE_COMPLETE' if completed else 'CAPTURE_INCOMPLETE','error':error,
                    'port':a.port,'baud':115200,'elapsed_pc_monotonic_seconds':elapsed,
                    'requested_seconds':a.seconds,'bytes':out.stat().st_size,'chunks':chunks,
                    'tail_complete':not last_byte or last_byte==b'\n',
                    'sha256':hashlib.sha256(out.read_bytes()).hexdigest(),
                    'scope':'Raw bytes unchanged. Capture completion does not imply CRC, CAN or application PASS. Serial opening may affect adapter control pins; connect MCU TX to adapter RX and common GND only.'}
            json.dump(report,mf,indent=2);mf.write('\n');mf.flush()
            print(json.dumps(report,indent=2))
    return 0 if completed else 1
if __name__=='__main__':raise SystemExit(main())
