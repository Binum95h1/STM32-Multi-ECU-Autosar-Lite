"""Export report tables from original UART bytes without promoting a failed capture."""
import argparse,csv,json
from pathlib import Path
from audit_log import audit,crc16

def export(log,out,mode='integrity',min_seconds=600,role=None):
    log=Path(log);out=Path(out)
    raw=log.read_bytes();result=audit(raw,mode,min_seconds,role)
    out.mkdir(parents=True,exist_ok=False)
    rows=[]
    for n,line in enumerate(raw.splitlines(),1):
        if not line or any(x<32 or x>126 for x in line):continue
        try:
            prefix,check=line.rsplit(b'|',1)
            if len(check)!=4 or int(check,16)!=crc16(prefix):continue
            tag,r,tick,seq,body=prefix.split(b'|',4)
            if tag!=b'@R2' or r not in (b'M',b'A',b'B'):continue
            tick=int(tick);seq=int(seq)
            if not 0<=tick<=0xFFFFFFFF or not 0<=seq<=0xFFFFFFFF:continue
            rows.append([n,r.decode(),tick,seq,body.decode()])
        except (ValueError,UnicodeError):continue
    with (out/'records.csv').open('w',encoding='utf-8-sig',newline='') as f:
        writer=csv.writer(f);writer.writerow(['source_line','role','uptime_ms','record_sequence','body']);writer.writerows(rows)
    result['input_file']=log.name;result['exported_crc_valid_records']=len(rows)
    result['export_scope']='CSV contains individually CRC-valid records only. The whole original input retains its audit verdict, including corrupt prefix, gaps and incomplete tail. CSV is not independent evidence of a complete run.'
    (out/'summary.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    failures='\n'.join('- '+x for x in result['failures']) or '- None detected within the selected audit scope.'
    (out/'REPORT.md').write_text(f'''# UART evidence report

Input `{log.name}`. SHA-256 `{result['sha256']}`. Original bytes {len(raw)}.

Audit **{result['status']}**, mode `{mode}`. Individually CRC-valid rows exported {len(rows)}.

## Findings

{failures}

`records.csv` is a traceable extraction with original line numbers. A failed raw capture remains failed even when valid rows can be exported. Keep the original raw file and its capture sidecar together with this report.

MCU uptime is not PC elapsed time or measured CAN-to-actuator latency. UART enqueue counts do not prove ACK or on-wire delivery. No experimental outcome is invented by this tool.
''',encoding='utf-8')
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('log');p.add_argument('--out',required=True)
    p.add_argument('--mode',choices=['integrity','endurance'],default='integrity');p.add_argument('--min-seconds',type=int,default=600);p.add_argument('--role',choices=['M','A','B']);a=p.parse_args()
    if a.min_seconds<=0:p.error('--min-seconds must be positive')
    result=export(a.log,a.out,a.mode,a.min_seconds,a.role)
    print('UART_REPORT_STATUS='+result['status']);print('LOCAL_REPORT='+str(Path(a.out)/'REPORT.md'))
    return 1 if result['failures'] else 0
if __name__=='__main__':raise SystemExit(main())
