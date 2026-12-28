# SPDX-License-Identifier: GPL-3.0-or-later
"""Use only hdiutil's newly attached virtual device. Exercise clean remounts."""
import os
import plistlib
import re
from pathlib import Path
from subprocess import check_output, check_call
import sys

fs, origin, phase = sys.argv[1:]
assert fs in ('apfs', 'hfsplus') and origin in ('provider','native') and phase in ('write','verify')
os.chdir('media')
image = Path(origin + ('-back' if phase=='verify' else '') + '.img').resolve()
assert image.is_file()
check_call(['sw_vers'])
def plist(*args):
    return plistlib.loads(check_output(args))

def compare(src, dest):
    check_call(['sudo','cmp',src,dest])

for attempt in range(2):
    devices = plist('hdiutil','attach','-nomount','-noverify','-noautoopen',
                    '-imagekey','diskimage-class=CRawDiskImage','-plist',str(image))['system-entities']
    disk = devices[0]['dev-entry']
    assert re.fullmatch(r'/dev/disk[0-9]+',disk)
    try:
        info = plist('diskutil','info','-plist',disk)
        assert info['Whole'] and info['TotalSize']==image.stat().st_size and not info['Internal']
        if phase=='write' and origin=='native' and attempt==0:
            check_call(['sudo','newfs_apfs' if fs=='apfs' else 'newfs_hfs','-v','QA',disk])
        vol = disk
        if fs=='apfs':
            containers = plist('diskutil','apfs','list','-plist')['Containers']
            related = [c for c in containers if any(s['DeviceIdentifier']==Path(disk).name
                       for s in c['PhysicalStores'])]
            assert len(related)==1 and len(related[0]['Volumes'])==1, related
            vol = '/dev/'+related[0]['Volumes'][0]['DeviceIdentifier']
        check_call(['diskutil','mount',vol])
        try:
            details = plist('diskutil','info','-plist',vol)
            assert details['FilesystemType']==('apfs' if fs=='apfs' else 'hfs')
            root = Path(details['MountPoint'])
            assert root.parent==Path('/Volumes')
            proof, keep, new = [root / n for n in ('PROOF.BIN','KEEP.BIN','NEW.BIN')]
            if phase=='write':
                if attempt==0:
                    if origin=='provider':
                        compare('proof.bin',proof)
                    else:
                        check_call(['sudo','cp','proof.bin',proof])
                    check_call(['sudo','cp','replacement.bin',proof])
                    check_call(['sudo','cp','keep.bin',keep])
                compare('replacement.bin',proof)
            else:
                compare('driver.bin',proof)
                if attempt==0:
                    compare('created.bin',new)
                    check_call(['sudo','rm',new])
                else:
                    check_call(['sudo','test','!','-e',new])
            compare('keep.bin',keep)
        finally:
            check_call(['diskutil','unmount',vol])
        if attempt:
            check_call(['diskutil','verifyVolume',vol])
    finally:
        check_call(['hdiutil','detach',disk])
print('MACOS_PASS',fs,origin,phase)
