"""Prove CSV extraction cannot turn corrupted evidence into overall PASS."""
from pathlib import Path
import csv,sys,tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from report_uart import export
from audit_log import crc16

def frame(seq,body):
    p=f'@R2|M|{seq*1000}|{seq}|{body}'.encode()
    return p+f'|{crc16(p):04X}\r\n'.encode()

def run():
    n=0
    for name,raw,passed,rows in [
        ('clean',frame(0,'[BOOT] FW=R2D141')+frame(1,'[READY]'),True,2),
        ('prefix',b'garbage\x00\n'+frame(0,'[BOOT]'),False,1),
        ('gap',frame(0,'[BOOT]')+frame(3,'[READY]'),False,2),
        ('empty',b'',False,0),
        ('tail',frame(0,'[BOOT]')+b'@R2|M|1000',False,1),
    ]:
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'raw.log';p.write_bytes(raw);out=Path(d)/'report'
            result=export(p,out)
            assert (not result['failures'])==passed
            assert result['exported_crc_valid_records']==rows
            assert p.read_bytes()==raw
            with (out/'records.csv').open(encoding='utf-8-sig',newline='') as f:
                records=list(csv.DictReader(f));assert len(records)==rows
                if name=='prefix':assert records[0]['source_line']=='2'
            assert result['status'] in (out/'REPORT.md').read_text()
            try:export(p,out)
            except FileExistsError:pass
            else:raise AssertionError('report overwritten')
            n+=1
    print('UART_REPORT_EXPORT_PASS='+str(n))
    return {'status':'PASS','groups':n,'scope':'Synthetic clean/corrupt/gapped/empty/truncated raw, original bytes and verdict preserved, no output overwrite.'}
if __name__=='__main__':run()
