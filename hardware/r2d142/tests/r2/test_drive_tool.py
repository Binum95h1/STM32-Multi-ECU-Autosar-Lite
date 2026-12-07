from pathlib import Path
import importlib.util,sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
import audit_drive
from audit_log import crc16

def run():
    def fixture(output=1,cap=80,change=None,revision='R2D138'):
        bodies=[f'[BOOT] FW={revision} PROTOCOL=2',f'[ABS CONTROL] REV={revision} START=160 STOP=80 CAP={cap}']
        for i in range(170):
            adc=1024 if i<50 else 2048 if i<100 else 4095 if i<150 else 0
            duty=max(0,adc-80)*cap*10//4015
            row=dict(ADC=adc,FILT=adc,ACT=int(adc>0),REQ_PM=duty,CAP=cap,OUT=output,PINS=(1 if adc else 0)*output,DCH=(1 if adc else 2)*output,ARM=1,BRK=0,DIR=0,DTC=0,V1=10 if i<50 else 20 if i<100 else 40 if i<150 else 0)
            if change:change(i,row)
            bodies.append('[DRIVE] '+' '.join(f'{k}={v}' for k,v in row.items()))
        chunks=[]
        for seq,b in enumerate(bodies):
            prefix=f'@R2|A|{seq*200}|{seq}|{b}'.encode();chunks.append(prefix+b'|'+f'{crc16(prefix):04X}'.encode()+b'\r\n')
        return b''.join(chunks)
    n=0
    def check(raw,fail,profile='run',sweep=True):
        nonlocal n
        r=audit_drive.audit(raw,profile,25,sweep);assert bool(r['failures'])==fail,r;n+=1;return r
    check(fixture(),False);check(fixture(0),False,'logic');check(fixture(cap=20),False,'run20')
    check(fixture(revision='R2D139'),False)
    check(fixture(revision='R2D140'),False)
    check(fixture(revision='R2D141'),False)
    check(fixture(revision='R2D142'),False)
    check(fixture()+b'\x00',True)
    check(fixture(change=lambda i,r:r.update(REQ_PM=900) if i==80 else None),True)
    check(fixture(change=lambda i,r:r.update(PINS=3) if i==80 else None),True)
    check(fixture(change=lambda i,r:r.update(PINS=0) if i==80 else None),True)
    check(fixture(change=lambda i,r:r.update(DCH=3) if i==80 else None),True)
    check(fixture(change=lambda i,r:r.update(DTC=2) if i==80 else None),True)
    check(fixture(change=lambda i,r:r.update(V1=10) if i<150 else None),True)
    check(fixture(change=lambda i,r:r.update(REQ_PM=100) if i>=150 else None),True)
    check(fixture(change=lambda i,r:r.update(OUT=0) if i==80 else None),True)
    check(fixture().replace(b'REV=R2D138',b'REV=OLD___'),True)
    print('DRIVE_AUDITOR_MODEL_PASS='+str(n));return {'status':'PASS','groups':n,'scope':'Synthetic CRC-framed fixtures only; no bench evidence.'}
if __name__=='__main__':run()
