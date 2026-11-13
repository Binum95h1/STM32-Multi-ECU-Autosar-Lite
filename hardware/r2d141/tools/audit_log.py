"""Audit original R2 bytes. No filtering away malformed records to obtain PASS."""
from pathlib import Path
import argparse,collections,hashlib,json,re,sys

def crc16(b):
    c=0xFFFF
    for x in b:
        c^=x<<8
        for _ in range(8):c=((c<<1)^0x1021)&0xFFFF if c&0x8000 else (c<<1)&0xFFFF
    return c

def endurance_schema(body, marker):
    """Validate complete Main snapshots, including duplicate and malformed fields."""
    u32=0xFFFFFFFF
    schemas={
        '[MAIN HEALTH]':dict(STOP=u32,ARM=1,AIR_AGE=u32,ABS_AGE=u32,SENSOR=5,DROP=u32,LOOP=u32),
        '[CAN DIAG]':dict(LEC=7,TEC=255,REC=255,EWGF=1,EPVF=1,BOFF=1),
        '[MAIN RX ABS]':dict(V1=255,V2=255,STATE=4,RX=u32,LOST=u32,SEQ=255),
        '[MAIN RX AIRBAG]':dict(DEPLOY=1,SEQ=255,RX=u32,LOST=u32),
    }
    def values(key):return re.findall(r'\b'+key+r'=([^\s|]+)',body)
    for key,maximum in schemas[marker].items():
        v=values(key)
        if len(v)!=1 or not re.fullmatch(r'[0-9]+',v[0]) or int(v[0])>maximum:return False
    if marker=='[MAIN HEALTH]':
        for key in ('RESTART','DUP'):
            v=values(key)
            if len(v)!=1 or not re.fullmatch(r'[0-9]+,[0-9]+',v[0]) or any(int(x)>u32 for x in v[0].split(',')):return False
    constants={'[CAN DIAG]':{'NODE':'MAIN','ID':'0x211'},'[MAIN RX ABS]':{'ID':'0x122'},'[MAIN RX AIRBAG]':{'ID':'0x111'}}
    for key,value in constants.get(marker,{}).items():
        if values(key)!=[value]:return False
    if marker=='[CAN DIAG]':
        if values('STATE')!=['ACTIVE'] or values('MODE')!=['STARTED']:return False
    return True

def audit(raw,mode='integrity',min_seconds=0,role=None):
    counts=collections.Counter();fail=[];peers={};examples=[];bodies=[]
    rx_spans={'abs':[], 'airbag':[]};health_ticks=[];diag_ticks=[]
    def bad(kind,n):
        counts[kind]+=1
        if len(examples)<20:examples.append({'line':n,'error':kind})
    if raw.count(b'\0'):counts['NUL']=raw.count(b'\0')
    if b'\xef\xbf\xbd' in raw:counts['replacement_utf8']=raw.count(b'\xef\xbf\xbd')
    if raw and not raw.endswith(b'\n'):bad('truncated_tail',len(raw.splitlines()))
    for i,line in enumerate(raw.splitlines(),1):
        if not line:continue
        # Exact PuTTY logging header, if present. Never arbitrary unframed data.
        if line.startswith(b'=~=~=~=~=~=~=~=~=~=~=~= PuTTY log ') and line.endswith(b' =~=~=~=~=~=~=~=~=~=~=~='):counts['putty_header']+=1;continue
        if any(x<32 or x>126 for x in line):bad('non_ascii_record',i);continue
        try:
            prefix,crc=line.rsplit(b'|',1)
            if len(crc)!=4 or int(crc,16)!=crc16(prefix):raise ValueError()
        except (ValueError,TypeError):bad('crc_or_frame',i);continue
        fields=prefix.split(b'|',4)
        if len(fields)!=5 or fields[0]!=b'@R2' or fields[1] not in [b'M',b'A',b'B']:bad('record_header',i);continue
        try:r=fields[1].decode();tick=int(fields[2]);seq=int(fields[3]);body=fields[4].decode();assert 0<=tick<=0xFFFFFFFF and 0<=seq<=0xFFFFFFFF
        except (ValueError,AssertionError):bad('record_fields',i);continue
        if role and r!=role:bad('unexpected_role',i)
        p=peers.setdefault(r,{'records':0,'boots':0,'segments':0,'span_ms':0,'gaps':0,'last_seq':None,'last_tick':None,'segment_boot':False,'pending_reset':False,'drop_max':0,'loop_max_ms':0})
        if p['last_seq'] is not None:
            d=(seq-p['last_seq'])&0xFFFFFFFF
            if d!=1:
                if seq==0 and p['last_seq']!=0:
                    if p['pending_reset'] and not p['segment_boot']:bad('sequence_reset_without_boot',i)
                    p['segments']+=1;p['pending_reset']=True;p['segment_boot']=False;p['last_tick']=None
                else:bad('record_sequence_gap_or_duplicate',i);p['gaps']+=1
        if p['last_tick'] is not None:
            dt=(tick-p['last_tick'])&0xFFFFFFFF
            if dt>0x7FFFFFFF:bad('uptime_backward_without_reset',i)
            else:p['span_ms']+=dt
        p['last_seq']=seq;p['last_tick']=tick;p['records']+=1
        if '[BOOT]' in body:p['boots']+=1;p['segment_boot']=True
        for key,target in [('DROP','drop_max'),('LOOP','loop_max_ms')]:
            v=re.search(r'\b'+key+r'=(\d+)',body)
            if v:p[target]=max(p[target],int(v[1]))
        if '[LOG FORMAT_TRUNCATED]' in body:bad('firmware_format_truncated',i)
        if re.search(r'\b(BOFF|TEC|REC|EWGF|EPVF)=[1-9]',body) or re.search(r'\bLEC=[1-6]\b',body):counts['unhealthy_can_sample']+=1
        if mode=='endurance' and r=='M':
            for marker in ('[MAIN HEALTH]','[CAN DIAG]','[MAIN RX ABS]','[MAIN RX AIRBAG]'):
                if marker in body and not endurance_schema(body,marker):bad('malformed_endurance_snapshot',i)
        if r=='M' and '[MAIN HEALTH]' in body:

            counts['main_health']+=1;health_ticks.append(tick)
            v=re.search(r'\bSTOP=(\d+)',body)
            if v:
                reason=int(v[1]);counts['main_stop_'+str(reason)]+=1
                if mode=='endurance' and reason not in (0,64) and tick>5000:counts['unexpected_stop_in_endurance']+=1
        if r=='M' and '[CAN DIAG]' in body:
            counts['main_diag']+=1;diag_ticks.append(tick)
        for marker,key in [('[MAIN RX ABS]','abs'),('[MAIN RX AIRBAG]','airbag')]:
            if r=='M' and marker in body:
                counts['main_'+key+'_rx']+=1
                value=re.search(r'\bRX=(\d+)',body)
                if value:rx_spans[key].append(int(value[1]))
                elif mode=='endurance':bad('malformed_application_counter',i)
        if mode=='endurance' and re.search(r'\bLOST=[1-9]',body):counts['application_gap_in_endurance']+=1
        bodies.append((r,tick,seq,body))
    if not bodies:fail.append('NO_VALID_R2_RECORDS')
    integrity=['NUL','replacement_utf8','truncated_tail','non_ascii_record','crc_or_frame','record_header','record_fields','unexpected_role','sequence_reset_without_boot','record_sequence_gap_or_duplicate','uptime_backward_without_reset','firmware_format_truncated']
    for k in integrity:
        if counts[k]:fail.append(k.upper())
    for r,p in peers.items():
        if p['pending_reset'] and not p['segment_boot']:fail.append(r+'_RESET_WITHOUT_BOOT')
        if p['drop_max']:fail.append(r+'_FIRMWARE_UART_RECORD_DROP')
    if mode=='endurance':
        m=peers.get('M')
        if m is None or m['span_ms']<min_seconds*1000:fail.append('MAIN_UPTIME_COVERAGE_TOO_SHORT')
        if not counts['main_health'] or not counts['main_abs_rx'] or not counts['main_airbag_rx']:fail.append('MAIN_APPLICATION_COVERAGE_MISSING')
        if m and m['boots']!=1:fail.append('ENDURANCE_EXPECTS_ONE_BOOT')
        usable=max(0,min_seconds-10)
        for key,hz in [('abs',10),('airbag',20)]:
            values=rx_spans[key]
            if len(values)<2 or any(b<a for a,b in zip(values,values[1:])) or values[-1]-values[0]<0.75*usable*hz:
                fail.append(key.upper()+'_RECEIVE_COUNTER_COVERAGE_LOW')
        for label,ticks in [('HEALTH',health_ticks),('DIAG',diag_ticks)]:
            if len(ticks)<max(1,0.75*usable):fail.append('MAIN_'+label+'_COVERAGE_LOW')
            if any(((b-a)&0xFFFFFFFF)>2500 for a,b in zip(ticks,ticks[1:])):fail.append('MAIN_'+label+'_GAP_OVER_2500MS')
        if counts['malformed_application_counter']:fail.append('MALFORMED_APPLICATION_COUNTER')
        if counts['malformed_endurance_snapshot']:fail.append('MALFORMED_ENDURANCE_SNAPSHOT')
        for k in ['unhealthy_can_sample','unexpected_stop_in_endurance','application_gap_in_endurance']:
            if counts[k]:fail.append(k.upper())
    return {'status':'REVIEW_REQUIRED' if fail else 'INTEGRITY_PASS' if mode=='integrity' else 'SAMPLED_ENDURANCE_PASS','mode':mode,'sha256':hashlib.sha256(raw).hexdigest(),'bytes':len(raw),'counts':dict(counts),'application_rx_spans':{k:({'first':v[0],'last':v[-1],'delta':v[-1]-v[0]} if v else None) for k,v in rx_spans.items()},'roles':peers,'failures':fail,'first_errors':examples,'scope':'All original raw lines CRC/sequence audit. MCU uptime spans are not PC wall-clock or physical stop latency. Functional phase outcomes require BENCH_PLAN observations. No claim of continuous CAN ESR.'}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('log');p.add_argument('--mode',choices=['integrity','endurance'],default='integrity');p.add_argument('--min-seconds',type=int,default=600);p.add_argument('--role',choices=['M','A','B']);a=p.parse_args()
    if a.min_seconds<=0:raise SystemExit('--min-seconds must be positive')
    f=Path(a.log);result=audit(f.read_bytes(),a.mode,a.min_seconds,a.role);out=f.with_suffix(f.suffix+'.r2audit.json');out.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');print(json.dumps(result,indent=2));print('LOCAL_REPORT='+str(out));sys.exit(1 if result['failures'] else 0)
if __name__=='__main__':main()
