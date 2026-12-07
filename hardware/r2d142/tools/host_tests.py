"""Host models use actual selected C layers and explicit MCAL mocks; no hardware."""
from pathlib import Path
import importlib.util,itertools,os,shutil,subprocess,sys,tempfile

def run(root,gcc,out):
    root=Path(root).resolve();out=Path(out).resolve()
    if os.name!='nt' or (str(root)+str(out)).isascii():
        return _run(root,gcc,out)
    # Windows GCC distributions may reject Unicode paths even though Python
    # supports them. Stage both compiler inputs and outputs together, then keep
    # every generated diagnostic in the originally requested report directory.
    temp_parent=Path(tempfile.gettempdir()).resolve()
    if not str(temp_parent).isascii():
        raise RuntimeError('HOST_ASCII_TEMP_REQUIRED; set TMP and TEMP to a writable ASCII directory')
    out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='autosar-host-',dir=temp_parent) as tmp:
        staged_root=Path(tmp)/'source';staged_out=Path(tmp)/'output'
        staged_root.mkdir();staged_out.mkdir()
        for name in ('cdp_code','tests','tools'):
            shutil.copytree(root/name,staged_root/name,ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
        shutil.copyfile(root/'source_manifest.json',staged_root/'source_manifest.json')
        try:
            result=_run(staged_root,gcc,staged_out)
            result['host_path_staging']={'enabled':True,'reason':'Windows GCC requires ASCII paths','outputs_copied_to_requested_directory':True}
            return result
        finally:
            shutil.copytree(staged_out,out,dirs_exist_ok=True)

def _run(root,gcc,out):
    root=Path(root).resolve();out=Path(out).resolve();out.mkdir(parents=True,exist_ok=True)
    projects={'MAIN':'main_autosar_f103c8_port','ABS':'abs_autosar_f103c8_can_r1','AIRBAG':'airbag_mpu6050_beep_r2'}
    rows=[];env=os.environ.copy();env['PATH']=str(Path(gcc).parent)+os.pathsep+env.get('PATH','')
    san=['-fsanitize=undefined','-fno-sanitize-recover=all'] if os.name!='nt' else []
    def suite(name,role,sources,flags=(),cases=(None,)):
        p=root/'cdp_code'/projects[role];exe=out/(name+('.exe' if os.name=='nt' else ''))
        inc=['-I'+str(p/d) for d in ['App','Swc','Rte','Mcal','EcuAbstraction','Services','Config','Base','Bsw']]
        flags=list(flags)+(['-DABS_COUNTS_PER_WHEEL_REV=1976.15f','-DABS_WHEEL_DIAMETER_MM=67.0f'] if role=='ABS' else [])
        files=[str((root/s[1:]) if s.startswith('@') else p/s) for s in sources]
        cmd=[str(gcc),'-std=c11','-O0','-g','-Wall','-Wextra','-Werror',*san,*flags,*inc,*files,'-o',str(exe)]
        c=subprocess.run(cmd,env=env,capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=90)
        (out/(name+'_compile.txt')).write_text(c.stdout+c.stderr,encoding='utf-8')
        if c.returncode:raise RuntimeError(name+' COMPILE_FAIL: '+c.stdout+c.stderr)
        logs=[]
        for case in cases:
            c=subprocess.run([str(exe)]+([] if case is None else [str(case)]),env=env,capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=30)
            logs.append(c.stdout+c.stderr)
            if c.returncode:
                (out/(name+'_run.txt')).write_text(''.join(logs),encoding='utf-8')
                raise RuntimeError(name+' CASE '+str(case)+' FAIL: '+c.stdout+c.stderr)
        (out/(name+'_run.txt')).write_text(''.join(logs),encoding='utf-8')
        print(name+'_PASS='+str(len(cases)),flush=True);rows.append({'name':name,'process_runs':len(cases),'status':'PASS','flags':list(flags)})
    main=['@tests/r2/test_main.c','Swc/MainNodeS.c','Swc/MainNodeS_Data.c','Rte/Rte_Main.c','EcuAbstraction/ComIf.c','Bsw/PduR.c','Bsw/PduR_PBcfg.c','Bsw/CanIf.c','Bsw/CanIf_PBcfg.c','Services/SchM.c','Services/PeerMonitor.c','tests/main_link_dependencies.c']
    for motors in (1,2):suite('main_n'+str(motors),'MAIN',main,['-DPHYSICAL_MOTOR_COUNT='+str(motors)],range(1,27))
    suite('main_report','MAIN',main,['-DPHYSICAL_MOTOR_COUNT=1'],[27])
    abs_src=['@tests/r2/test_abs.c','Swc/AbsNodeS.c','Rte/Rte_Abs.c','EcuAbstraction/ComIf.c','EcuAbstraction/MotorIf.c','Services/SchM.c','Services/PeerMonitor.c','Services/Throttle.c','tests/host_can_rx_stub.c']
    for motor,diag,verbose,cal in itertools.product((0,1),repeat=4):
        flags=[f'-DABS_MOTOR_OUTPUT_ENABLE={motor}',f'-DABS_RX_DIAGNOSTICS={diag}',f'-DABS_VERBOSE_LOG={verbose}',f'-DABS_ENCODER_CALIBRATED={cal}','-DPHYSICAL_MOTOR_COUNT=1']
        suite(f'abs_m{motor}d{diag}v{verbose}c{cal}','ABS',abs_src,flags,list(range(1,33))+[34,35] if cal else [22])
    suite('abs_report','ABS',abs_src,['-DABS_RX_DIAGNOSTICS=1','-DABS_VERBOSE_LOG=0','-DABS_ENCODER_CALIBRATED=1'],[33])
    for cap in (20,80):
        suite(f'abs_cap{cap}','ABS',abs_src,['-DABS_MOTOR_OUTPUT_ENABLE=1','-DABS_ENCODER_CALIBRATED=1',f'-DABS_PWM_MAX_PERCENT={cap}'],[24,25,26,27,28,29,30,31,32])
    for motor,cal in itertools.product((0,1),repeat=2):
        suite(f'abs_two_m{motor}c{cal}','ABS',abs_src,[f'-DABS_MOTOR_OUTPUT_ENABLE={motor}',f'-DABS_ENCODER_CALIBRATED={cal}','-DPHYSICAL_MOTOR_COUNT=2'],[21,22] if cal else [22])
    air=['@tests/r2/test_airbag.c','Swc/AirbagS.c','Rte/Rte_Airbag.c','EcuAbstraction/AccelIf.c','EcuAbstraction/BuzzerIf.c','EcuAbstraction/ComIf.c']
    for buzzer in (0,1):suite('airbag_b'+str(buzzer),'AIRBAG',air,[f'-DAIRBAG_BUZZER_OUTPUT_ENABLE={buzzer}'],range(1,26))
    suite('airbag_report','AIRBAG',air,['-DAIRBAG_BUZZER_OUTPUT_ENABLE=1'],[28])
    for buzzer in (0,1):suite('airbag_inject_b'+str(buzzer),'AIRBAG',air,[f'-DAIRBAG_BUZZER_OUTPUT_ENABLE={buzzer}','-DPROJECT_TEST_HOOKS=1','-DAIRBAG_TEST_SENSOR_FAULT=1'],[26,27])
    suite('freeze_peer','MAIN',['@tests/r2/test_freeze_peer.c','Services/PeerMonitor.c'])
    suite('common','MAIN',['@tests/r2/test_common.c','Services/PeerMonitor.c','Services/Det.c','Mcal/Uart.c'],['-DUART_HOST_TEST'])
    suite('watchdog','ABS',['@tests/r2/test_watchdog.c','Services/SystemHealth.c'],['-DHEALTH_HOST_MODEL','-DPROJECT_IWDG_ENABLE=1'])
    suite('adc','MAIN',['@tests/r2/test_adc.c'],['-DADC_HOST_TEST'])
    for role in projects:
        suite('can_tx_'+role.lower(),role,['@tests/r2/test_can_tx.c','Mcal/Can_PBcfg.c'],['-DCAN_TEST_'+role])
    for role in ('MAIN','ABS'):
        suite('can_rx_'+role.lower(),role,['@tests/r2/test_freeze_can_rx.c','Mcal/Can_PBcfg.c'],['-DCAN_TEST_'+role])
    for role in projects:
        suite('diag_'+role.lower(),role,['@tests/r2/test_freeze_diag.c','EcuAbstraction/ComIf.c'],['-DCAN_TEST_'+role])
    suite('main_i2c','MAIN',['@tests/r2/test_main_i2c.c'])
    suite('airbag_i2c_errors','AIRBAG',['@tests/r2/test_airbag_i2c_errors.c'],cases=range(1,7))
    suite('lcd_recovery','MAIN',['@tests/r2/test_lcd_recovery.c','EcuAbstraction/LcdIf.c'])
    for pin,probe in ((10,0),(10,1),(8,1)):
        suite(f'pwm_pa{pin}_probe{probe}','ABS',['@tests/r2/test_pwm.c'],[f'-DABS_PWM_MOTOR1_PIN={pin}',f'-DABS_PIN_PROBE={probe}'])
    suite('throttle','ABS',['@tests/r2/test_throttle.c','Services/Throttle.c'])
    suite('direction_gpio','ABS',['@tests/r2/test_direction_gpio.c'])
    helpers={}
    for name in ['run_i2c_tail','run_buzzer','run_quiet']:
        spec=importlib.util.spec_from_file_location(name,root/'tests/airbag'/(name+'.py'));mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
        helpers[name]=mod.run(root/'cdp_code'/projects['AIRBAG'],gcc,out/name)
    spec=importlib.util.spec_from_file_location('r2_tool_tests',root/'tests/r2/test_tools.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    helpers['r2_tools']=mod.run()
    spec=importlib.util.spec_from_file_location('r2_release_tests',root/'tests/r2/test_release.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    helpers['r2_release']=mod.run()
    spec=importlib.util.spec_from_file_location('drive_tool_tests',root/'tests/r2/test_drive_tool.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    helpers['drive_tool']=mod.run()
    spec=importlib.util.spec_from_file_location('capture_tool_tests',root/'tests/r2/test_capture_tool.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    helpers['capture_tool']=mod.run()
    spec=importlib.util.spec_from_file_location('report_uart_tests',root/'tests/r2/test_report_uart.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    helpers['report_uart']=mod.run()
    return {'status':'PASS','sanitizer':'UBSan' if san else 'none (Windows native)','suites':rows,'process_runs':sum(x['process_runs'] for x in rows),'helpers':helpers,'scope':'Selected actual C SWC/RTE/communication/sensor/UART/control with deterministic host mocks and register models. No physical CAN, sensor, PWM, watchdog reset or stopping-latency validation.'}
