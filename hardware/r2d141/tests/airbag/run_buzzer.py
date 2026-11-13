"""Test actual BuzzerIf state against modeled time/GPIO, including tick wrap."""
from pathlib import Path
import os,subprocess

def run(root,gcc,output):
    root=Path(root).resolve();output=Path(output).resolve();output.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy();env['PATH']=str(Path(gcc).parent)+os.pathsep+env.get('PATH','')
    inc=['-I'+str(root/d) for d in ['App','Swc','Rte','Mcal','EcuAbstraction','Services','Config','Base','Bsw']]
    sanitizer=['-fsanitize=undefined','-fno-sanitize-recover=all'] if os.name!='nt' else []
    results=[]
    for gap in (100,150,200):
        for enabled in (0,1):
            name=f'b{enabled}_gap{gap}';exe=output/(name+('.exe' if os.name=='nt' else ''))
            command=[str(gcc),'-std=c11','-Wall','-Wextra','-Werror',*sanitizer,
                     '-DAIRBAG_BUZZER_OUTPUT_ENABLE='+str(enabled),
                     '-DAIRBAG_BUZZER_ON_MS='+str(gap)+'U','-DAIRBAG_BUZZER_OFF_MS='+str(gap)+'U',
                     *inc,str(Path(__file__).with_name('test_buzzer_pattern.c')),
                     str(root/'EcuAbstraction/BuzzerIf.c'),'-o',str(exe)]
            p=subprocess.run(command,env=env,capture_output=True,text=True)
            (output/(name+'_build.txt')).write_text(p.stdout+p.stderr,encoding='utf-8')
            if p.returncode:raise RuntimeError('BUZZER_HOST_COMPILE_FAILED: '+p.stdout+p.stderr)
            p=subprocess.run([str(exe)],env=env,capture_output=True,text=True,timeout=15)
            (output/(name+'_run.txt')).write_text(p.stdout+p.stderr,encoding='utf-8')
            expected=f'HOST_BUZZER_PATTERN_PASS=17 OUT={enabled} ON_MS={gap} OFF_MS={gap}'
            if p.returncode or expected not in p.stdout:raise RuntimeError('BUZZER_HOST_FAILED: '+p.stdout+p.stderr)
            print(expected,flush=True);results.append({'output':enabled,'on_ms':gap,'off_ms':gap,'case_groups':17,'status':'PASS'})
    print('HOST_BUZZER_TOTAL_PASS=102',flush=True)
    return {'status':'PASS','case_groups':102,'variants':results,'scope':'Actual BuzzerIf, mocked tick/GPIO; not physical sound level, current or MCU timing.'}
