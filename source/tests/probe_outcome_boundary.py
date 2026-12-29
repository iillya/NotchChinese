"""Pure acceptance checks: no Windows calls and no host process creation."""
import sys
sys.dont_write_bytecode = True
from run_probe import probe_succeeded, menu_geometry_valid, isolated_environment, read_statuses, host_processes_healthy
from pathlib import Path
import tempfile
import json


def main():
    base = {'APPDATA':'original','LOCALAPPDATA':'original','SystemRoot':'C:\\Windows'}
    with tempfile.TemporaryDirectory(prefix='Notch-environment-check-') as directory:
        status = Path(directory) / 'status.jsonl'
        status.write_bytes(b'{"success": true}\n{"message":"\xe4')
        assert read_statuses(status) == [{'success': True}]
        status.write_bytes(b'{"success": true}\ninvalid\n')
        try:
            read_statuses(status)
        except json.JSONDecodeError:
            pass
        else:
            raise AssertionError('A malformed complete record must remain a failure')
        isolated = isolated_environment(base, Path(directory))
        assert base['APPDATA'] == 'original' and isolated['SystemRoot'] == base['SystemRoot']
        for key in ['APPDATA','LOCALAPPDATA','USERPROFILE','HOME','TEMP','TMP']:
            assert Path(isolated[key]).is_relative_to(directory) and Path(isolated[key]).is_dir()
        assert (Path(isolated['USERPROFILE']) / 'Desktop').is_dir()
    names = ['File','Edit','Project','Devices','View','Help']
    rows = [{'name':name,'x':index*42,'y':0,'width':42 if name!='Help' else 220,'height':22}
            for index,name in enumerate(names)]
    controls = [0,0,64,22,64,0,176,22]
    assert menu_geometry_valid(rows, controls)
    spaced = [row | {'width': 263} if row['name'] == 'Help' else row for row in rows]
    assert menu_geometry_valid(spaced, controls + [0, 0, 0, 0, 43])
    assert not menu_geometry_valid(spaced, controls)
    assert not menu_geometry_valid(rows, controls + [0, 0, 0, 0, -1])
    assert not menu_geometry_valid(rows[:-1], controls)
    assert not menu_geometry_valid(rows, [0]*8)
    assert not menu_geometry_valid([row | {'width':38} if row['name']=='File' else row for row in rows], controls)
    assert not menu_geometry_valid([row | {'width':42} if row['name']=='Help' else row for row in rows], controls)
    assert not menu_geometry_valid([row | {'x':999} if row['name']=='Help' else row for row in rows], controls)
    good = {'statuses':[{'success':True,'slug':{'hookState':3,'enabled':True,'translated':16}}],
            'timedOut':False,'mainVisibleAfterSeconds':1.0,'activeAfterTermination':0,'fixtureUnchanged':True,
            'launcherExitCodeBeforeTermination':259,'builderExitsBeforeTermination':[{'pid':123,'exitCode':259}]}
    assert probe_succeeded(good,production=True,fixture=True,display=True)
    cases = [dict(timedOut=True),dict(incomplete=True),dict(activeAfterTermination=1),
             dict(fixtureUnchanged=False),dict(mainVisibleAfterSeconds=None),dict(statuses=[]),
             dict(statuses=[{'success':'false'}])]
    for changes in cases:
        assert not probe_succeeded(good | changes,production=True,fixture=True)
    for code in (1, 5, 125, 0xc0000005, 0xc0000409, None):
        assert not probe_succeeded(good | {'builderExitsBeforeTermination':[{'pid':123,'exitCode':code}]},
                                   production=True,fixture=True)
        assert not probe_succeeded(good | {'launcherExitCodeBeforeTermination':code},
                                   production=True,fixture=True)
    assert not probe_succeeded(good | {'builderExitsBeforeTermination':[]},production=True,fixture=True)
    assert probe_succeeded(good | {'builderExitsBeforeTermination':[{'pid':123,'exitCode':0}]},
                           production=True,fixture=True)
    gateway = good | {'baselineGateway':True,'launcherExitCodeBeforeTermination':1}
    assert host_processes_healthy(gateway, True)
    for changes in ({'mainVisibleAfterSeconds':None}, {'builderExitsBeforeTermination':[]},
                    {'builderExitsBeforeTermination':[{'pid':123,'exitCode':0}]},
                    {'builderExitsBeforeTermination':[{'pid':123,'exitCode':0xc0000005}]},
                    {'launcherExitCodeBeforeTermination':0xc0000409}, {'baselineGateway':False}):
        assert not host_processes_healthy(gateway | changes, True)
    for slug in ({'hookState':-2,'enabled':True,'translated':0},
                 {'hookState':3,'enabled':False,'translated':16},
                 {'hookState':3,'enabled':True,'translated':0}):
        assert not probe_succeeded(good | {'statuses':[{'success':True,'slug':slug}]},
                                   production=True,fixture=True,display=True)
    assert not probe_succeeded(good,production=False,fixture=True)
    assert probe_succeeded(good | {'probeRecords':4},production=False,fixture=True)
    assert not probe_succeeded(good,production=True,fixture=True,uniform=True,hits=True)
    assert probe_succeeded(good | {'uniformMenuWidths':True,'menuCenterHitsMatch':True},
                           production=True,fixture=True,uniform=True,hits=True)
    print('PASS: no success for invisible/exited host, timeout, leaked Job, modified fixture, failed backend or missing requested frames')


if __name__ == '__main__':
    main()
