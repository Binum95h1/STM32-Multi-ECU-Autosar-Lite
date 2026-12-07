"""Negative parser and endurance-coverage tests. No MCU or serial device access."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from audit_log import audit,crc16

def frame(seq=0,tick=10,body='[BOOT] FW=R2',role='M'):
    b=f'@R2|{role}|{tick}|{seq}|{body}'.encode()
    return b+f'|{crc16(b):04X}\r\n'.encode()

def run():
    checks=0
    def check(value):
        nonlocal checks
        assert value;checks+=1
    check(crc16(b'123456789')==0x29B1)
    good=frame()+frame(1,20,'[READY]')+frame(2,1000,'[MAIN HEALTH] STOP=0 DROP=0 LOOP=2')
    check(audit(good)['status']=='INTEGRITY_PASS')
    variants=[good+b'\0',good[:-1],good.replace(b'FW=R2',b'FW=R3'),good+frame(2,1000),good+frame(7,1100),b'garbage\n'+good,good+frame(3,900),good+frame(3,1100,'[LOG FORMAT_TRUNCATED]'),good+frame(3,1100,'[MAIN HEALTH] STOP=0 DROP=1'),good+frame(3,1100,role='B')]
    for b in variants:check(bool(audit(b,role='M')['failures']))
    reset=good+frame()+frame(1,20,'[READY]');check(audit(reset)['status']=='INTEGRITY_PASS')
    check(bool(audit(good,mode='endurance',min_seconds=600)['failures']))
    sparse=good+frame(3,600010,'[MAIN RX ABS] RX=6000 LOST=0')+frame(4,600011,'[MAIN RX AIRBAG] RX=12000 LOST=0')
    check(bool(audit(sparse,'endurance',600)['failures']))
    records=[frame()];seq=1
    for second in range(601):
        for body in [f'[MAIN HEALTH] STOP=0 ARM=1 AIR_AGE=10 ABS_AGE=20 SENSOR=1 RESTART=0,0 DUP=0,0 DROP=0 LOOP=2',f'[CAN DIAG] NODE=MAIN ID=0x211 LEC=0 TEC=0 REC=0 EWGF=0 EPVF=0 BOFF=0 STATE=ACTIVE MODE=STARTED',f'[MAIN RX ABS] ID=0x122 V1=0 V2=0 STATE=0 RX={second*10} LOST=0 SEQ=0',f'[MAIN RX AIRBAG] ID=0x111 DEPLOY=0 SEQ=0 RX={second*20} LOST=0']:
            records.append(frame(seq,second*1000+10,body));seq+=1
    endurance=b''.join(records)
    check(audit(endurance,'endurance',600)['status']=='SAMPLED_ENDURANCE_PASS')
    check(bool(audit(endurance+frame(seq,600012,'[CAN DIAG] LEC=3 TEC=0'),'endurance',600)['failures']))
    check(bool(audit(endurance+frame(seq,600012,'[MAIN HEALTH] STOP=4'),'endurance',600)['failures']))
    frozen=endurance.replace(b'RX=6000',b'RX=0000')
    # Preserve record CRCs when simulating a genuine application counter regression.
    parts=[]
    for line in frozen.splitlines():
        prefix=line.rsplit(b'|',1)[0];parts.append(prefix+f'|{crc16(prefix):04X}\r\n'.encode())
    check(bool(audit(b''.join(parts),'endurance',600)['failures']))
    # Every mutation is reframed with a valid CRC; failures must be semantic.
    for old,new in [(b'ARM=1',b''),(b'TEC=0',b'TEC=256'),(b'EWGF=0',b'EWGF=2'),
                    (b'LOOP=2',b'LOOP=bad'),(b'STOP=0',b'STOP=0 STOP=0'),
                    (b'NODE=MAIN',b'NODE=ABS'),(b'ID=0x122',b'ID=0x121'),
                    (b'DEPLOY=0',b'DEPLOY=2'),(b'RESTART=0,0',b'RESTART=0,x'),
                    (b'LOST=0',b''),(b'REC=0',b'REC=-1'),(b'STATE=ACTIVE',b'STATE=UNKNOWN')]:
        parts=[]
        for line in endurance.replace(old,new).splitlines():
            prefix=line.rsplit(b'|',1)[0];parts.append(prefix+f'|{crc16(prefix):04X}\r\n'.encode())
        result=audit(b''.join(parts),'endurance',600)
        check('MALFORMED_ENDURANCE_SNAPSHOT' in result['failures'])
    print(f'R2_TOOL_AUDIT_PASS={checks}; RAW_CORRUPTION_NOT_FILTERED; COVERAGE_CHECKED')
    return {'status':'PASS','parser_groups':checks,'scope':'Synthetic raw parser and receive/periodic coverage tests. No physical UART evidence.'}
if __name__=='__main__':run()
