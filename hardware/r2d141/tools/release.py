"""R2 reproducible source builds and explicitly selected MCU operations. Python 3.10+."""
from pathlib import Path
from datetime import datetime
import argparse,hashlib,json,os,re,shlex,shutil,struct,subprocess,sys,zipfile
ROOT=Path(__file__).resolve().parents[1]
REVISION='R2D141'
PACKAGE_REVISION='R2D141-TB6612-REPORT1'
PROJECTS={'MAIN':('main_autosar_f103c8_port','main_node_autosar_lite_f103'),'ABS':('abs_autosar_f103c8_can_r1','abs_autosar_reg_f103'),'AIRBAG':('airbag_mpu6050_beep_r2','airbag_mpu6050_beep_r2')}
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def write(p,d):Path(p).write_text(json.dumps(d,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
def source_files(root):
    return sorted(p for p in Path(root).rglob('*') if p.is_file() and (p.suffix.lower() in {'.c','.h','.s','.ld','.inc','.mk'} or p.name=='Makefile'))
def sources():return {p.relative_to(ROOT).as_posix():sha(p) for name,_ in PROJECTS.values() for p in source_files(ROOT/'cdp_code'/name)}
def check():
    expected=json.loads((ROOT/'source_manifest.json').read_text(encoding='utf-8'))
    if sources()!=expected:raise RuntimeError('SOURCE_FILES_CHANGED; review and create a new revision/manifest, do not bypass guards')
    delivery=json.loads((ROOT/'delivery_manifest.json').read_text(encoding='utf-8'))
    for n,h in delivery.items():
        p=ROOT/n
        if not p.is_file() or p.is_symlink() or sha(p)!=h:raise RuntimeError('DELIVERY_FILE_CHANGED_OR_MISSING: '+n)
    for name in ['Base/Project_Protocol.h','Services/PeerMonitor.c','Services/PeerMonitor.h','Services/SystemHealth.c','Services/SystemHealth.h','Services/Det.c','Services/SchM.c','Services/SchM.h']:
        if len({sha(ROOT/'cdp_code'/p/name) for p,_ in PROJECTS.values()})!=1:raise RuntimeError('COMMON_SOURCE_DRIFT: '+name)
    print('R2_PACKAGE_SOURCE_CHECK_PASS; NO_MCU_ACCESS',flush=True)
def one(seq,label):
    values=list(seq)
    if len(values)!=1:raise RuntimeError(label+'_EXPECTED_ONE: '+str(values))
    return values[0]
def executable(selected):
    path=Path(selected).expanduser()
    return path.resolve() if path.is_file() else (Path(found).resolve() if (found:=shutil.which(str(selected))) else None)

def gnu_make(selected):
    path=executable(selected)
    if path:
        try:
            result=subprocess.run([str(path),'--version'],capture_output=True,timeout=10)
            if result.returncode==0 and b'GNU Make' in result.stdout:return str(path)
        except (OSError,subprocess.TimeoutExpired):pass
    return None

def compiler(args):
    ide_selected=getattr(args,'ide',None) or os.environ.get('ECU_IDE');ide=Path(ide_selected) if ide_selected else None
    suffix='.exe' if os.name=='nt' else ''
    if args.arm_bin:gcc=executable(Path(args.arm_bin)/('arm-none-eabi-gcc'+suffix))
    elif ide:
        gcc=one(ide.glob('plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*/tools/bin/arm-none-eabi-gcc'+suffix),'ARM_GCC')
    else:gcc=executable('arm-none-eabi-gcc')
    if not gcc or not gcc.is_file():raise RuntimeError('ARM_GCC_MISSING; add toolchain to PATH or use --arm-bin / --ide / ECU_IDE')
    selected_make=getattr(args,'make',None)
    if selected_make:
        make=gnu_make(selected_make)
        if not make:raise RuntimeError('GNU_MAKE_REQUIRED_FOR_EXPLICIT_MAKE: '+str(selected_make))
    else:
        candidates=list(ide.glob('plugins/com.st.stm32cube.ide.mcu.externaltools.make.win32_*/tools/bin/make.exe')) if ide else []
        candidates+=['make','mingw32-make']
        make=next((tool for candidate in candidates if (tool:=gnu_make(candidate))),None)
    # No compatible GNU Make is needed: the Python backend handles the limited,
    # checked-in Makefile syntax and builds into the same isolated source tree.
    env=os.environ.copy();env['PATH']=str(gcc.resolve().parent)+os.pathsep+(str(Path(make).resolve().parent)+os.pathsep if make else '')+env.get('PATH','')
    for k in ['MAKEFLAGS','MFLAGS','EXTRA_CFLAGS','CFLAGS','LDFLAGS']:env.pop(k,None)
    return gcc.resolve(),make,env

def build_settings(project,extra_flags):
    text=(project/'Makefile').read_text(encoding='utf-8').replace('\\\n',' ')
    variables={}
    for name,op,value in re.findall(r'^([A-Za-z_]+)[ \t]*([?:+]?=)[ \t]*(.*)$',text,re.M):
        if op=='+=':variables[name]=variables.get(name,'')+' '+value
        elif op!='?=' or name not in variables:variables[name]=value
    variables['EXTRA_CFLAGS']=shlex.join(extra_flags)
    def expand(value,depth=0):
        if depth>12:raise RuntimeError('RECURSIVE_MAKE_VARIABLE')
        value=re.sub(r'\$\(wildcard ([^)]+)\)',lambda m:' '.join(p.relative_to(project).as_posix() for pattern in m[1].split() for p in sorted(project.glob(pattern))),value)
        value=re.sub(r'\$\(([A-Za-z_]+)\)',lambda m:expand(variables[m[1]],depth+1),value)
        if '$(' in value:raise RuntimeError('UNSUPPORTED_MAKE_EXPRESSION: '+value)
        return value
    source_name='SRCS' if 'SRCS' in variables else 'C_SOURCES'
    settings={key:shlex.split(expand(variables[key])) for key in ('CFLAGS','INCLUDES','LDFLAGS',source_name)}
    settings['sources']=settings.pop(source_name)
    settings['stem']=expand(variables.get('PROJECT',variables.get('TARGET','')))
    startup=one(project.glob('startup_*.s'),'STARTUP_SOURCE')
    settings['startup']=startup.name
    # Use the actual assembly/link recipes, preserving the Airbag Makefile's
    # CPU-only assembly and linker flags instead of assuming Main's commands.
    objects=[str(Path(source).with_suffix('.o')).replace('\\','/') for source in settings['sources']]+[startup.with_suffix('.o').name]
    variables.update(CC='__COMPILER__',OBJS=' '.join(objects),OBJECTS=' '.join(objects))
    link=one((line.strip() for line in text.splitlines() if line.startswith('\t$(CC)') and ' -c ' not in line),'LINK_RECIPE')
    settings['link']=shlex.split(expand(link.replace('$@',settings['stem']+'.elf')))[1:]
    asm=one((line.strip() for line in text.splitlines() if line.startswith('\t$(CC)') and ' -c ' in line and '$(INCLUDES)' not in line),'ASSEMBLY_RECIPE')
    settings['assembly']=shlex.split(expand(asm.replace('$<',startup.name).replace('$@',objects[-1])))[1:]
    return settings

def build_with_python(gcc,project,extra_flags,log,env):
    cfg=build_settings(project,extra_flags);suffix='.exe' if gcc.suffix.lower()=='.exe' else ''
    with log.open('wb') as stream:
        def run(command):
            command=list(map(str,command));stream.write(('$ '+shlex.join(command)+'\n').encode());stream.flush()
            result=subprocess.run(command,cwd=project,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=300)
            stream.write(result.stdout+f'\nNATIVE_EXIT_CODE={result.returncode}\n'.encode());stream.flush()
            if result.returncode:raise RuntimeError('NATIVE_COMMAND_FAILED: '+str(log)+'\n'+result.stdout.decode(errors='replace')[-2500:])
        for source in cfg['sources']:
            run([gcc,*cfg['CFLAGS'],*cfg['INCLUDES'],'-c',source,'-o',str(Path(source).with_suffix('.o'))])
        run([gcc,*cfg['assembly']]);run([gcc,*cfg['link']])
        run([gcc.with_name('arm-none-eabi-objcopy'+suffix),'-O','binary',cfg['stem']+'.elf',cfg['stem']+'.bin'])
        run([gcc.with_name('arm-none-eabi-size'+suffix),cfg['stem']+'.elf'])
def native(cmd,log,env=None,cwd=None):
    p=subprocess.run(list(map(str,cmd)),cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=300)
    log.parent.mkdir(parents=True,exist_ok=True);log.write_bytes(p.stdout+f'\nNATIVE_EXIT_CODE={p.returncode}\n'.encode())
    if p.returncode:raise RuntimeError('NATIVE_COMMAND_FAILED: '+str(log)+'\n'+p.stdout.decode(errors='replace')[-2500:])
    return p.stdout

def elf_image(path):
    d=Path(path).read_bytes();h=struct.unpack_from('<16sHHIIIIIHHHHHH',d)
    if h[0][:6]!=b'\x7fELF\x01\x01' or h[2]!=40:raise RuntimeError('EXPECTED_ARM_ELF32')
    seg=[]
    for i in range(h[10]):
        typ,off,v,a,size,mem,flags,align=struct.unpack_from('<IIIIIIII',d,h[5]+i*h[9])
        if typ==1 and size and 0x08000000<=a<0x08010000:
            if off+size>len(d) or a+size>0x08010000:raise RuntimeError('ELF_FLASH_RANGE')
            seg.append((a,d[off:off+size]))
    if not seg:raise RuntimeError('ELF_SEGMENT_MISSING')
    image=bytearray(max(a+len(b) for a,b in seg)-0x08000000)
    for a,b in seg:image[a-0x08000000:a-0x08000000+len(b)]=b
    return bytes(image)
def image_checks(binary,elf,nm,env,out,role):
    b=binary.read_bytes()
    if elf_image(elf)!=b:raise RuntimeError('BIN_ELF_MISMATCH: '+role)
    symbols={}
    # The Windows Arm tools can use a Unicode working directory but some builds
    # decode absolute Unicode filename arguments through the active code page.
    for line in native([nm,'-n',elf.name],out/'symbols.txt',env,cwd=elf.parent).decode().splitlines():
        fields=line.split()
        if len(fields)==3:
            try:symbols[fields[2]]=int(fields[0],16)
            except ValueError:pass
    sp,reset=struct.unpack_from('<II',b)
    if sp!=0x20005000 or reset!=(symbols['Reset_Handler']|1):raise RuntimeError('RESET_VECTOR_INVALID')
    irq=struct.unpack_from('<I',b,4*(16+38))[0]
    if irq!=(symbols['USART2_IRQHandler']|1) or irq==(symbols['Default_Handler']|1):raise RuntimeError('UART_IRQ_VECTOR_INVALID')
    if role in ('MAIN','ABS') and struct.unpack_from('<I',b,4*(16+21))[0]!=(symbols['CAN1_RX1_IRQHandler']|1):raise RuntimeError('CAN_IRQ_VECTOR_INVALID')
    static_ram=symbols['_end']-0x20000000
    if len(b)>65536 or static_ram+2048>20480:raise RuntimeError('OFFICIAL_C8_MEMORY_LIMIT')
    largest=[]
    for p in out.rglob('*.su'):
        for line in p.read_text().splitlines():
            f=line.split('\t')
            if len(f)>=3:
                try:largest.append({'function':f[0].split(':')[-1],'bytes':int(f[1]),'kind':f[2]})
                except ValueError:pass
    return {'bin_elf_match':True,'flash_image_bytes':len(b),'static_ram_bytes':static_ram,'static_ram_remaining_bytes':20480-static_ram,'reserved_stack_min_bytes':2048,'vectors':'PASS','largest_compiler_stack_frames':sorted(largest,key=lambda x:x['bytes'],reverse=True)[:8],'stack_scope':'Compiler per-function .su only; not complete call-chain/libc/IRQ high-water proof.'}
def flags_for(profile):
    if profile not in ('logic','run','run20','sensor-fault','watchdog-logic','pin-test-pa8','pin-test-pa10'):raise RuntimeError('UNKNOWN_BUILD_PROFILE')
    out=1 if profile in ('run','run20') else 0;wdg=1 if profile=='watchdog-logic' else 0
    flags=[f'-DABS_PWM_MAX_PERCENT={20 if profile=="run20" else 80}', f'-DABS_PWM_MOTOR1_PIN={8 if profile=="pin-test-pa8" else 10}', f'-DABS_PIN_PROBE={1 if profile.startswith("pin-test-") else 0}', '-DPHYSICAL_MOTOR_COUNT=1',f'-DPROJECT_IWDG_ENABLE={wdg}',f'-DABS_MOTOR_OUTPUT_ENABLE={out}','-DABS_RX_DIAGNOSTICS=1','-DABS_VERBOSE_LOG=0','-DABS_ENCODER_DIAGNOSTICS=1','-DABS_ENCODER_CALIBRATED=1','-DABS_COUNTS_PER_WHEEL_REV=1976.15f','-DABS_WHEEL_DIAMETER_MM=67.0f','-DAIRBAG_SENSOR_ONLY=0','-DAIRBAG_BUZZER_OUTPUT_ENABLE=1','-DAIRBAG_BUZZER_ON_MS=100U','-DAIRBAG_BUZZER_OFF_MS=100U']
    if profile=='sensor-fault':flags+=['-DPROJECT_TEST_HOOKS=1','-DAIRBAG_TEST_SENSOR_FAULT=1']
    elif profile=='watchdog-logic':flags+=['-DPROJECT_TEST_HOOKS=1','-DPROJECT_TEST_STALL_AT_MS=10000U']
    return flags

def build(args,out):
    gcc,make,env=compiler(args);tool=native([gcc,'--version'],out/'gcc.txt',env).decode().strip();target=native([gcc,'-dumpmachine'],out/'target.txt',env).strip()
    if target!=b'arm-none-eabi':raise RuntimeError('WRONG_ARM_TARGET')
    nm=gcc.with_name('arm-none-eabi-nm'+('.exe' if os.name=='nt' else ''))
    report={'revision':REVISION,'package_revision':PACKAGE_REVISION,'status':'BUILDING','profile':args.profile,'protocol':2,'hardware_access':False,'toolchain':tool,'build_backend':'GNU Make' if make else 'Python (checked-in Makefile recipes)','flags':flags_for(args.profile),'source_manifest_sha256':(sha(ROOT/'source_manifest.json') if (ROOT/'source_manifest.json').is_file() else None),'images':{}}
    for role,(name,stem) in PROJECTS.items():
        if args.profile.startswith('pin-test-') and role!='ABS':continue
        print('ISOLATED_ARM_BUILD_START='+role,flush=True);dst=out/'source'/name;dst.mkdir(parents=True)
        for p in source_files(ROOT/'cdp_code'/name):
            q=dst/p.relative_to(ROOT/'cdp_code'/name);q.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(p,q)
        if make:native([make,'-B','all','size','EXTRA_CFLAGS='+' '.join(report['flags'])],out/(role+'_build.txt'),env,cwd=dst)
        else:build_with_python(gcc,dst,report['flags'],out/(role+'_build.txt'),env)
        folder=out/'firmware'/role;folder.mkdir(parents=True)
        for ext in ['bin','elf','map']:shutil.copyfile(dst/(stem+'.'+ext),folder/(stem+'.'+ext))
        # Stack files stay beside isolated sources for audit.
        info=image_checks(folder/(stem+'.bin'),folder/(stem+'.elf'),nm,env,dst,role)
        report['images'][role]={'bin':(folder/(stem+'.bin')).relative_to(out).as_posix(),'elf':(folder/(stem+'.elf')).relative_to(out).as_posix(),'bytes':(folder/(stem+'.bin')).stat().st_size,'sha256':sha(folder/(stem+'.bin')),'checks':info}
        print(role+'_ARM_IMAGE_PASS=True',flush=True)
    report['status']='PASS';write(out/'result.json',report);print('R2_BUILD_PASS; PROFILE='+args.profile+'; BUILD_DIR='+str(out),flush=True)
    return report

def journal(text):
    folder=ROOT/'reports';folder.mkdir(parents=True,exist_ok=True)
    with (folder/'journal.log').open('a',encoding='utf-8') as f:f.write('\n\n## '+datetime.now().isoformat(timespec='seconds')+'\n\n'+text+'\n')
def programmer_cli(explicit=None):
    # An explicit selection is authoritative: never silently flash with another
    # installation when the selected path is invalid.
    selected=explicit or os.environ.get('STM32_CLI')
    if selected:
        path=Path(selected.strip('"'))
        if not path.is_file():raise RuntimeError('STM32_CLI_MISSING: '+str(path)+'; set STM32_CLI to STM32_Programmer_CLI.exe')
        return path
    found=shutil.which('STM32_Programmer_CLI.exe') or shutil.which('STM32_Programmer_CLI')
    if found:return Path(found)
    for folder in (os.environ.get('ProgramFiles',r'C:\Program Files'),os.environ.get('ProgramFiles(x86)',r'C:\Program Files (x86)')):
        path=Path(folder)/'STMicroelectronics/STM32Cube/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe'
        if path.is_file():return path
    raise RuntimeError('STM32_CLI_MISSING; set "STM32_CLI=<full path to STM32_Programmer_CLI.exe>" or use --cli')

def flash(args,out):
    if not getattr(args,'sn',None) or not args.sn.strip():raise RuntimeError('FLASH_REQUIRES_EXPLICIT --sn; select the connected probe serial')
    if not args.probe_on or args.probe_on!=args.role or not args.motor_power_disconnected:raise RuntimeError('REQUIRES --probe-on ROLE and --motor-power-disconnected; probe serial alone does not identify ECU')
    build_dir=Path(args.build_dir).resolve();result=json.loads((build_dir/'result.json').read_text(encoding='utf-8'));role=args.role
    if result.get('revision')!=REVISION:raise RuntimeError('BUILD_REVISION_MISMATCH')
    if result.get('status')!='PASS' or result.get('protocol')!=2:raise RuntimeError('NOT_A_PASS_R2_BUILD')
    if result.get('flags')!=flags_for(result.get('profile')):raise RuntimeError('BUILD_PROFILE_FLAGS_MISMATCH')
    if result['source_manifest_sha256']!=sha(ROOT/'source_manifest.json'):raise RuntimeError('BUILD_SOURCE_REVISION_MISMATCH')
    if result['profile'] in ('run','run20') and not args.logic_acceptance_passed:raise RuntimeError('RUN_REQUIRES --logic-acceptance-passed after completing BENCH_PLAN.md')
    if result['profile'] in ('run','run20') and not getattr(args,'motor_supply_12v',False):raise RuntimeError('MOTOR_RUN_REQUIRES --motor-supply-12v; known GA25 motor is rated 12 V, not 20 V')
    if result['profile']=='watchdog-logic' and not args.only_one_watchdog_target:raise RuntimeError('WATCHDOG_TEST_ONE_ECU_AT_A_TIME; add --only-one-watchdog-target')
    if result['profile'].startswith('pin-test-') and (role!='ABS' or not getattr(args,'pin_test_load_disconnected',False)):
        raise RuntimeError('PIN_TEST_REQUIRES_ABS_AND --pin-test-load-disconnected; unplug ENA and all loads from test pin')
    image=result['images'][role];p=(build_dir/image['bin']).resolve()
    if not p.is_relative_to(build_dir) or sha(p)!=image['sha256'] or p.stat().st_size!=image['bytes']:raise RuntimeError('BUILD_BIN_GUARD_FAILED')
    cli=programmer_cli(args.cli)
    connection=[str(cli),'-c','port=SWD','sn='+args.sn,'mode=NORMAL','freq=100']
    data=native(connection+['-w',p,'0x08000000','-v'],out/'flash.txt')
    print(data.decode(errors='replace'),flush=True)
    if b'error:' in data.lower() or b'download verified successfully' not in data.lower():raise RuntimeError('PROGRAMMER_VERIFY_FAILED')
    rb=out/'readback.bin';data=native(connection+['-u','0x08000000',str(image['bytes']),rb],out/'read.txt')
    if b'error:' in data.lower() or not rb.is_file() or rb.read_bytes()!=p.read_bytes():raise RuntimeError('MCU_READBACK_MISMATCH')
    d={'status':'PASS','profile':result['profile'],'role':role,'bytes':image['bytes'],'sha256':image['sha256'],'readback_sha256':sha(rb),'target_asserted_by_user':args.probe_on,'physical_testing':'PENDING','hardware_access_attempted':True,'explicit_reset_run':False};write(out/'result.json',d);journal('FLASH/READBACK PASS '+json.dumps(d)+'\nThis is programming integrity, not runtime acceptance. Driver/motor power disconnected.')
    print('R2_FLASH_READBACK_PASS='+role+'; NO_EXPLICIT_RESET_RUN; RUNTIME=PENDING')

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('action',choices=['check','test','build','flash'])
    ap.add_argument('--profile',choices=['logic','run','run20','sensor-fault','watchdog-logic','pin-test-pa8','pin-test-pa10'],default='logic');ap.add_argument('--out');ap.add_argument('--ide');ap.add_argument('--arm-bin');ap.add_argument('--make',help='Explicit GNU Make executable; auto-fallback to Python when not supplied');ap.add_argument('--gcc');ap.add_argument('--build-dir');ap.add_argument('--role',choices=list(PROJECTS));ap.add_argument('--probe-on',choices=list(PROJECTS));ap.add_argument('--cli');ap.add_argument('--sn');ap.add_argument('--motor-power-disconnected',action='store_true');ap.add_argument('--logic-acceptance-passed',action='store_true');ap.add_argument('--only-one-watchdog-target',action='store_true');ap.add_argument('--pin-test-load-disconnected',action='store_true');ap.add_argument('--motor-supply-12v',action='store_true')
    args=ap.parse_args();out=None;created=False
    try:
        check()
        if args.action=='check':return
        out=Path(args.out).resolve() if args.out else ROOT/'reports'/(args.action+'_'+datetime.now().strftime('%Y%m%d_%H%M%S_%f'))
        out.mkdir(parents=True,exist_ok=False);created=True
        if args.action=='build':build(args,out)
        elif args.action=='test':
            from host_tests import run
            gcc=executable(args.gcc or 'gcc')
            if not gcc:raise RuntimeError('HOST_GCC_MISSING; add native GCC to PATH or set --gcc')
            result=run(ROOT,gcc,out);result['compiler']=native([gcc,'--version'],out/'compiler_version.txt').decode(errors='replace').strip();result['source_manifest_sha256']=sha(ROOT/'source_manifest.json');write(out/'result.json',result);print('R2_HOST_TESTS_PASS; PROCESS_RUNS='+str(result['process_runs']))
        elif args.action=='flash':
            if not args.build_dir or not args.role:raise RuntimeError('FLASH_REQUIRES --build-dir and --role')
            flash(args,out)
        if args.action in ('test','build'):journal(args.action.upper()+' PASS; report='+str(out/'result.json')+'; no MCU access.')
        print('LOCAL_REPORT='+str(out/'result.json'))
    except Exception as exc:
        if out is not None and created:write(out/'failure.json',{'status':'FAIL','error':str(exc)})
        journal(args.action.upper()+' FAIL: '+str(exc))
        print('R2_STATUS=FAIL\nERROR='+str(exc));sys.exit(1)
if __name__=='__main__':main()
