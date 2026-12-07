"""Compute CPR from repeated marked-wheel rotations. Input CSV start,end,turns,direction."""
import argparse,csv,json,math,statistics
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('csv');p.add_argument('--diameter-mm',type=float,default=67.0);a=p.parse_args();rows=[]
if a.diameter_mm<=0:raise SystemExit('diameter must be positive')
for r in csv.DictReader(Path(a.csv).open(newline='',encoding='utf-8-sig')):
    start,end=int(r['start']),int(r['end']);turns=float(r['turns']);direction=r['direction'].strip().lower()
    if not (0<=start<=65535 and 0<=end<=65535 and turns>0 and direction in ('forward','reverse')):raise SystemExit('Bad row: '+str(r))
    delta=(end-start)%65536 if direction=='forward' else (start-end)%65536
    # A single 16-bit endpoint pair cannot disambiguate more than one counter wrap.
    if not delta:raise SystemExit('Zero delta/ambiguous full counter wrap; split into smaller runs')
    rows.append({'counts':delta,'turns':turns,'direction':direction,'counts_per_rev':delta/turns})
if len(rows)<3:raise SystemExit('Need at least 3 marked-wheel runs, preferably both directions; each run <65536 counts')
mean=statistics.mean(r['counts_per_rev'] for r in rows);spread=statistics.stdev(r['counts_per_rev'] for r in rows)
report={'runs':rows,'counts_per_rev_mean':mean,'sample_stddev_counts_per_rev':spread,'wheel_diameter_mm':a.diameter_mm,'circumference_cm':math.pi*a.diameter_mm/10,'scope':'Repeatability of user-marked endpoints only; not traceable speed accuracy. Do not change firmware constants automatically.'}
print(json.dumps(report,indent=2));Path(a.csv).with_suffix('.calibration.json').write_text(json.dumps(report,indent=2)+'\n')
