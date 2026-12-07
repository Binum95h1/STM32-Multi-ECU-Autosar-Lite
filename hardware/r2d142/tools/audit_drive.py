"""Review all raw R2D138/R2D139/R2D140/R2D141/R2D142 ABS UART bytes plus requested duty and direction command traces.
A passing trace is not a physical waveform/pin/speed-calibration measurement.
"""
from pathlib import Path
import argparse,json,re,statistics,sys
from audit_log import audit as integrity_audit

def audit(raw,profile='logic',min_seconds=25,sweep=False):
    base=integrity_audit(raw,role='A');fail=list(base['failures']);rows=[];markers=0;bad=[]
    def flag(s):
        if s not in fail:fail.append(s)
    cap=20 if profile=='run20' else 80;output=0 if profile=='logic' else 1
    required={'ADC','FILT','ACT','REQ_PM','CAP','OUT','PINS','DCH','ARM','BRK','DIR','DTC','V1'}
    for n,line in enumerate(raw.splitlines(),1):
        try:
            parts=line.rsplit(b'|',1)[0].split(b'|',4);role=parts[1];tick=int(parts[2]);body=parts[4].decode('ascii')
        except (IndexError,ValueError,UnicodeError):continue
        if role!=b'A':continue
        if re.search(r'\[ABS CONTROL\] REV=(?:R2D138|R2D139|R2D140|R2D141|R2D142)\b',body):markers+=1
        if '[DRIVE]' not in body:continue
        d={k:int(v) for k,v in re.findall(r'\b([A-Z][A-Z0-9_]*)=(\d+)\b',body)}
        if not required<=d.keys():flag('MALFORMED_DRIVE_RECORD');bad.append(n);continue
        d.update(tick=tick,line=n);rows.append(d)
        if not (0<=d['ADC']<=4095 and 0<=d['FILT']<=4095 and d['ACT'] in (0,1) and d['ARM'] in (0,1) and d['BRK'] in (0,1) and d['DIR'] in (0,1) and 0<=d['DCH']<=0xFFFFFFFF):flag('DRIVE_FIELD_RANGE')
        if d['CAP']!=cap or d['OUT']!=output:flag('WRONG_PROFILE_OR_CAP')
        if d['REQ_PM']>cap*10:flag('DUTY_OVER_CAP')
        if d['PINS'] not in (0,1,2):flag('INVALID_DIRECTION_PAIR')
        if d['DTC']:flag('DRIVE_FAULT_PRESENT')
        if (not d['ACT'] or not d['ARM'] or d['BRK']) and d['REQ_PM']:flag('NONZERO_REQUEST_WHILE_INHIBITED')
        if not output and d['PINS']:flag('LOGIC_PROFILE_DIRECTION_NOT_OFF')
        # Requested DIR can differ from applied direction while ramping down.
        if output and d['REQ_PM'] and not d['PINS']:flag('DUTY_WITHOUT_DIRECTION')
    p=base['roles'].get('A',{})
    if p.get('boots')!=1:flag('EXPECT_ONE_BOOT')
    if markers!=1:flag('EXPECT_SUPPORTED_R2_CONTROL_MARKER')
    if len(rows)<max(5,int(min_seconds*2.5)):flag('DRIVE_TRACE_TOO_SPARSE')
    span=0
    if rows:
        span=(rows[-1]['tick']-rows[0]['tick'])&0xFFFFFFFF
        if span<min_seconds*1000:flag('DRIVE_WINDOW_TOO_SHORT')
        for x,y in zip(rows,rows[1:]):
            dt=(y['tick']-x['tick'])&0xFFFFFFFF
            if dt>1000:flag('DRIVE_GAP_OVER_1S')
            delta=(y['DCH']-x['DCH'])&0xFFFFFFFF
            if delta>1000:flag('DIRECTION_COUNTER_BACKWARDS_OR_EXCESSIVE')
            steady=all(z['ACT'] and z['ARM'] and not z['BRK'] and z['ADC']>=200 and z['PINS'] for z in (x,y)) and x['DIR']==y['DIR'] and abs(x['ADC']-y['ADC'])<=32
            if steady and delta:flag('DIRECTION_TRANSITIONS_IN_SAMPLED_STEADY_REGION')
        tail=rows[-4:]
        if len(tail)<4 or any(x['ADC']>80 or x['REQ_PM'] or x['PINS'] for x in tail):flag('FINAL_NEUTRAL_RELEASE_NOT_OBSERVED')
    buckets=[]
    if sweep:
        for lo,hi in [(700,1300),(1700,2400),(3800,4095)]:
            eligible=[]
            for d in rows:
                expected=max(0,d['FILT']-80)*cap*10//4015
                if lo<=d['ADC']<=hi and abs(d['ADC']-d['FILT'])<=64 and abs(d['REQ_PM']-expected)<=20 and d['ACT']:
                    eligible.append(d)
            b={'adc_range':[lo,hi],'samples':len(eligible),'requested_duty_percent_median':statistics.median([d['REQ_PM']/10 for d in eligible]) if eligible else None,'reported_speed_cm_s_median':statistics.median([d['V1'] for d in eligible]) if eligible else None}
            buckets.append(b)
            if len(eligible)<3:flag('SWEEP_STABLE_PLATEAU_MISSING')
        if all(b['samples']>=3 for b in buckets):
            duty=[b['requested_duty_percent_median'] for b in buckets];speed=[b['reported_speed_cm_s_median'] for b in buckets]
            if not duty[0]<duty[1]<duty[2]:flag('DUTY_NOT_INCREASING_IN_SWEEP')
            if output and not speed[0]<speed[1]<speed[2]:flag('REPORTED_SPEED_TREND_NEEDS_REVIEW')
    return {'status':'REVIEW_REQUIRED' if fail else 'TRACE_PASS_BOARD_OBSERVATION_PENDING','profile':profile,'failures':fail,'integrity':base,'drive_records':len(rows),'drive_span_ms':span,'requested_duty_percent_max':max([d['REQ_PM']/10 for d in rows],default=0),'direction_change_counter_last':rows[-1]['DCH'] if rows else None,'sweep':buckets,'malformed_lines':bad[:10],'scope':'Raw CRC/counter integrity and sampled software command trace only. DCH counts requested GPIO pair changes, not measured pin movement. V1 is encoder-derived firmware output, not calibrated physical speed. Manual brake/collision/link/reversal and electrical checks require observations.'}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('log');p.add_argument('--profile',choices=['logic','run20','run'],default='logic');p.add_argument('--min-seconds',type=int,default=25);p.add_argument('--sweep',action='store_true');a=p.parse_args()
    if a.min_seconds<=0:raise SystemExit('--min-seconds must be positive')
    f=Path(a.log);out=f.with_suffix(f.suffix+'.driveaudit.json')
    if out.exists():raise SystemExit('Audit result already exists; preserve it and select a new result/log name')
    d=audit(f.read_bytes(),a.profile,a.min_seconds,a.sweep);out.write_text(json.dumps(d,indent=2)+'\n',encoding='utf-8');print(json.dumps(d,indent=2));print('LOCAL_REPORT='+str(out));sys.exit(bool(d['failures']))
if __name__=='__main__':main()
