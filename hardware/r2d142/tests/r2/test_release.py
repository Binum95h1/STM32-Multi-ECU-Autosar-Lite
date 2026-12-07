"""Exercise flashing safety/integrity gates using a fake CLI function, never hardware."""
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import contextlib,io,json,sys,tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
import release

def portability():
    count=0
    for name,stem in release.PROJECTS.values():
        project=release.ROOT/'cdp_code'/name;flags=release.flags_for('logic')
        cfg=release.build_settings(project,flags)
        assert cfg['stem']==stem and cfg['sources']
        assert all((project/source).is_file() for source in cfg['sources'])
        assert all(flag in cfg['CFLAGS'] for flag in flags)
        assert cfg['assembly'][-4:]==['-c',cfg['startup'],'-o',str(Path(cfg['startup']).with_suffix('.o'))]
        assert cfg['link'][-2:]==['-o',stem+'.elf']
        assert len([arg for arg in cfg['link'] if arg.endswith('.o')])==len(cfg['sources'])+1
        # Preserve the different checked-in link/assembly recipes.
        assert ('-std=c11' in cfg['link'])==('airbag' not in name)
        assert ('-std=c11' in cfg['assembly'])==('airbag' not in name)
        count+=1
    with tempfile.TemporaryDirectory() as tmp:
        t=Path(tmp);gcc=t/('arm-none-eabi-gcc.exe' if release.os.name=='nt' else 'arm-none-eabi-gcc');gcc.write_text('fake tool; never executed')
        args=SimpleNamespace(arm_bin=str(t),ide=None,make=None)
        with patch.dict(release.os.environ,{'ECU_IDE':''}),patch.object(release,'gnu_make',return_value=None):
            selected,make,env=release.compiler(args)
            assert selected==gcc.resolve() and make is None
            assert Path(env['PATH'].split(release.os.pathsep)[0]).resolve()==t.resolve()
            args.make='explicit-invalid-make'
            try:release.compiler(args)
            except RuntimeError as exc:assert 'GNU_MAKE_REQUIRED' in str(exc)
            else:assert False
        count+=1
    print('R2_PORTABLE_BUILD_MODEL_PASS='+str(count)+'; NO_TOOLCHAIN_OR_MCU_ACCESS')
    return count

def run():
    count=portability()
    with tempfile.TemporaryDirectory() as tmp:
        t=Path(tmp);build=t/'build';build.mkdir();binary=build/'demo.bin';binary.write_bytes(b'R2_MODEL_IMAGE')
        cli=t/'fake_cli';cli.write_text('not executable; calls are intercepted')
        out=t/'flash';out.mkdir()
        d={'revision':release.REVISION,'status':'PASS','protocol':2,'profile':'logic','flags':release.flags_for('logic'),'source_manifest_sha256':release.sha(release.ROOT/'source_manifest.json'),'images':{'ABS':{'bin':'demo.bin','bytes':binary.stat().st_size,'sha256':release.sha(binary)}}}
        def report():release.write(build/'result.json',d)
        a=SimpleNamespace(probe_on='ABS',role='ABS',motor_power_disconnected=True,build_dir=str(build),logic_acceptance_passed=False,only_one_watchdog_target=False,cli=str(cli),sn='FAKE_PROBE_NO_HARDWARE')
        real_native,real_journal=release.native,release.journal
        calls=[];behavior='pass'
        def fake(cmd,log,env=None):
            calls.append(list(map(str,cmd)))
            if '-w' in cmd:return b'Error: Data mismatch' if behavior=='verify_error' else b'Download verified successfully'
            Path(cmd[-1]).write_bytes(b'WRONG' if behavior=='bad_read' else binary.read_bytes());return b'Data read successfully'
        release.native=fake;release.journal=lambda s:None
        def invoke(fail):
            nonlocal count
            report();caught=False
            try:
                with contextlib.redirect_stdout(io.StringIO()):release.flash(a,out)
            except RuntimeError:caught=True
            assert caught==fail;count+=1
        try:
            assert release.programmer_cli(str(cli))==cli
            try:release.programmer_cli(str(t/'missing_cli'))
            except RuntimeError:pass
            else:assert False
            count+=1
            a.sn=None;invoke(True);assert not calls;a.sn='FAKE_PROBE_NO_HARDWARE'
            d['revision']='R2C119';invoke(True);d['revision']=release.REVISION
            a.probe_on='MAIN';invoke(True);a.probe_on='ABS'
            a.motor_power_disconnected=False;invoke(True);a.motor_power_disconnected=True
            d['profile']='run';d['flags']=release.flags_for('run');invoke(True)
            a.logic_acceptance_passed=True;invoke(True)
            a.motor_supply_12v=True;invoke(False)
            d['profile']='run20';d['flags']=release.flags_for('run20');a.logic_acceptance_passed=False;invoke(True)
            a.logic_acceptance_passed=True;invoke(False)
            a.logic_acceptance_passed=False;a.motor_supply_12v=False
            d['profile']='watchdog-logic';d['flags']=release.flags_for('watchdog-logic');invoke(True)
            d['profile']='pin-test-pa8';d['flags']=release.flags_for('pin-test-pa8');invoke(True)
            a.pin_test_load_disconnected=True;invoke(False)
            a.pin_test_load_disconnected=False
            d['profile']='logic';d['flags']=release.flags_for('logic')
            binary.write_bytes(b'changed');invoke(True);binary.write_bytes(b'R2_MODEL_IMAGE')
            d['flags']=[];invoke(True);d['flags']=release.flags_for('logic')
            d['source_manifest_sha256']='bad';invoke(True);d['source_manifest_sha256']=release.sha(release.ROOT/'source_manifest.json')
            behavior='verify_error';invoke(True)
            behavior='bad_read';invoke(True)
            behavior='pass';invoke(False)
            assert calls and all(c[0]==str(cli) for c in calls);count+=1
        finally:release.native,release.journal=real_native,real_journal
    print('R2_FLASH_GUARD_MODEL_PASS='+str(count)+'; NO_NATIVE_CLI_OR_MCU_ACCESS')
    return {'status':'PASS','groups':count,'scope':'Fake CLI callable only; tests target assertions, flags, hash, verify error text and byte readback. No real programmer or MCU.'}
if __name__=='__main__':run()
