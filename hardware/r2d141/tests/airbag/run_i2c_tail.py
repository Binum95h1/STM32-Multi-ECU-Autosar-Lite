"""Exercise actual receive function with modeled register readiness and delayed final byte."""
from pathlib import Path
import os
import subprocess


def run(root, gcc, output):
    root=Path(root); output=Path(output); output.mkdir(parents=True,exist_ok=True)
    source=(root/'Mcal/I2c.c').read_text()
    start=source.index('uint8_t I2C_ReadRegMulti(')
    opening=source.index('{',start); depth=1; end=opening+1
    while depth:
        if source[end]=='{':depth+=1
        elif source[end]=='}':depth-=1
        end+=1
    function=source[start:end]
    # Redirect DR reads only; preserve actual control flow/ACK/POS/IRQ operations.
    function=function.replace('(uint8_t)I2C1->DR','Model_ReadDR()')
    template=Path(__file__).with_name('i2c_tail_model.c').read_text()
    generated=template.replace('/* ACTUAL_RECEIVE_FUNCTION */',function)
    cfile=output/'actual_receive_model.c'; cfile.write_text(generated)
    exe=output/('receive_model.exe' if os.name=='nt' else 'receive_model')
    env=os.environ.copy();env['PATH']=str(Path(gcc).parent)+os.pathsep+env.get('PATH','')
    cmd=[str(gcc),'-std=c11','-Wall','-Wextra','-Werror',str(cfile),'-o',str(exe)]
    if os.name!='nt':cmd+=['-fsanitize=undefined','-fno-sanitize-recover=all']
    p=subprocess.run(cmd,capture_output=True,text=True,env=env)
    (output/'compile.txt').write_text(p.stdout+p.stderr)
    if p.returncode:raise RuntimeError('I2C_MODEL_COMPILE_FAILED: '+p.stdout+p.stderr)
    p=subprocess.run([str(exe.resolve())],capture_output=True,text=True,timeout=30,env=env)
    (output/'run.txt').write_text(p.stdout+p.stderr)
    if p.returncode or 'HOST_I2C_RECEIVE_MODEL_PASS=' not in p.stdout:
        raise RuntimeError('I2C_MODEL_FAILED: '+p.stdout+p.stderr)
    print(p.stdout.strip(),flush=True)
    return {'status':'PASS','case_runs':int(p.stdout.strip().split('=')[-1]),
            'scope':'Actual I2C_ReadRegMulti control flow; modeled DR availability, BTF/RXNE, STOP, IRQ mask and failures. Not an electrical or cycle-accurate STM32 model; does not reproduce/prove the physical R1 fault.'}
