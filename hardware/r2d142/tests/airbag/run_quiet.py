"""Actual EcuM startup regression and actual Dio RAM-register model."""
from pathlib import Path
import os,subprocess

def run(root,gcc,output):
    root=Path(root).resolve();output=Path(output).resolve();output.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy();env['PATH']=str(Path(gcc).parent)+os.pathsep+env.get('PATH','')
    includes=['-I'+str(root/d) for d in ['App','Swc','Rte','Mcal','EcuAbstraction','Services','Config','Base','Bsw']]
    san=['-fsanitize=undefined','-fno-sanitize-recover=all'] if os.name!='nt' else []
    results=[]
    link_guards=0
    print('HOST_QUIET_LINK_REV=R2_HOSTFIX1 NO_SECTION_GC=1',flush=True)
    for enabled in (0,1):
        for name,count,sources in [('startup',8,[root/'Bsw/EcuM.c',root/'EcuAbstraction/BuzzerIf.c']),('gpio',6,[])]:
            exe=output/(f'{name}_b{enabled}'+('.exe' if os.name=='nt' else ''))
            source=Path(__file__).with_name('test_'+name+'_quiet.c')
            dependencies=[Path(__file__).with_name('ecum_unused_dependencies.c')] if name=='startup' else []
            command=[str(gcc),'-std=c11','-Wall','-Wextra','-Werror',*san,
                     '-DAIRBAG_BUZZER_OUTPUT_ENABLE='+str(enabled),*includes,str(source),*map(str,sources),
                     *map(str,dependencies),'-o',str(exe)]
            p=subprocess.run(command,env=env,capture_output=True,text=True)
            (output/(exe.stem+'_build.txt')).write_text(p.stdout+p.stderr,encoding='utf-8')
            if p.returncode:raise RuntimeError('QUIET_HOST_COMPILE_FAILED: '+p.stdout+p.stderr)
            p=subprocess.run([str(exe)],env=env,capture_output=True,text=True,timeout=15)
            (output/(exe.stem+'_run.txt')).write_text(p.stdout+p.stderr,encoding='utf-8')
            expected=f'HOST_{name.upper()}_QUIET_PASS={count} OUT={enabled}'
            if p.returncode or expected not in p.stdout:raise RuntimeError('QUIET_HOST_TEST_FAILED: '+p.stdout+p.stderr)
            print(expected,flush=True);results.append({'suite':name,'output':enabled,'case_groups':count,'status':'PASS'})
            if name=='startup':
                p=subprocess.run([str(exe),'--unexpected-init'],env=env,capture_output=True,text=True,timeout=15)
                (output/(exe.stem+'_link_guard.txt')).write_text(p.stdout+p.stderr,encoding='utf-8')
                if p.returncode!=86 or 'UNEXPECTED_ECUM_DEPENDENCY:Mcu_Init' not in p.stderr:
                    raise RuntimeError('ECUM_LINK_MOCK_FAIL_FAST_GUARD_FAILED: '+p.stdout+p.stderr)
                link_guards+=1
    print('HOST_QUIET_TOTAL_PASS=28',flush=True)
    print('HOST_ECUM_LINK_GUARD_PASS='+str(link_guards),flush=True)
    return {'status':'PASS','case_groups':28,'variants':results,'link_mock_fail_fast_checks':link_guards,
            'link_revision':'R2_HOSTFIX1','section_gc_required':False,
            'scope':'Actual EcuM startup with mock sensor/time/GPIO; actual Dio with RAM registers. No electrical power-on/off/reset/glitch proof.'}
