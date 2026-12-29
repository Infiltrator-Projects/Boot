# SPDX-License-Identifier: GPL-3.0-or-later
"""Use only hdiutil's newly attached virtual device. Exercise clean remounts."""
import os
import plistlib
import re
from pathlib import Path
from subprocess import check_output, check_call
import sys
import time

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

def apfs_volume(disk, entities):
    """Resolve a single attached raw image, including a synthesised disk."""
    # hdiutil may return the APFS container before the virtual physical
    # store. Restrict discovery to identifiers bound to the verified image.
    names = {Path(e['dev-entry']).name for e in entities
             if re.fullmatch(r'/dev/disk[0-9]+', e.get('dev-entry', ''))}
    if Path(disk).name not in names:
        raise RuntimeError('APFS attachment changed')
    for _ in range(30):
        related = []
        for c in plist('diskutil','apfs','list','-plist').get('Containers', []):
            stores = [s['DeviceIdentifier'] for s in c.get('PhysicalStores', [])]
            ref = c.get('ContainerReference', '')
            if ref in names or names.intersection(stores):
                related.append((ref, stores, c.get('Volumes', [])))
        if len(related) > 1:
            raise RuntimeError('Multiple APFS containers for one test image')
        if related:
            ref, stores, volumes = related[0]
            if len(stores) > 1 or len(volumes) > 1:
                raise RuntimeError('Expected a single APFS store and volume')
            if len(stores) == 1 and len(volumes) == 1:
                target = volumes[0]['DeviceIdentifier']
                if (not re.fullmatch(r'disk[0-9]+', ref) or
                        not re.fullmatch(r'disk[0-9]+', stores[0]) or
                        not re.fullmatch(re.escape(ref) + r's[0-9]+', target)):
                    raise RuntimeError('Unexpected APFS device topology')
                print('APFS store', stores[0], 'container', ref, 'volume', target, flush=True)
                return '/dev/' + target
        # Publishing the new container after newfs_apfs can be asynchronous.
        time.sleep(0.5)
    raise RuntimeError(f'APFS volume unavailable on attached devices {sorted(names)}')

for attempt in range(2):
    devices = plist('hdiutil','attach','-nomount','-noverify','-noautoopen',
                    '-imagekey','diskimage-class=CRawDiskImage','-plist',str(image))['system-entities']
    disk = devices[0]['dev-entry']
    assert re.fullmatch(r'/dev/disk[0-9]+',disk)
    try:
        info = plist('diskutil','info','-plist',disk)
        # diskutil calls this WholeDisk on newer macOS releases. Verify the
        # backing path independently before permitting any format operation.
        print({k:info.get(k) for k in ('WholeDisk','Whole','TotalSize','Internal',
               'DeviceIdentifier','VirtualOrPhysical','BusProtocol','Content')},flush=True)
        images = plist('hdiutil','info','-plist')['images']
        match = [record for record in images if 'image-path' in record and
                 Path(record['image-path']).resolve()==image and
                 any(d.get('dev-entry')==disk for d in record['system-entities'])]
        assert len(match)==1 and info['DeviceIdentifier']==Path(disk).name
        assert info.get('WholeDisk',info.get('Whole',False)) and info['TotalSize']==image.stat().st_size
        assert info.get('VirtualOrPhysical')=='Virtual' or info.get('BusProtocol')=='Disk Image'
        if phase=='write' and origin=='native' and attempt==0:
            check_call(['sudo','newfs_apfs' if fs=='apfs' else 'newfs_hfs','-v','QA',disk])
        vol = disk
        if fs=='apfs':
            vol = apfs_volume(disk, match[0]['system-entities'])
        check_call(['diskutil','mount',vol])
        try:
            details = plist('diskutil','info','-plist',vol)
            print({k:details.get(k) for k in ('FilesystemType','MountPoint','DeviceIdentifier')},flush=True)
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
