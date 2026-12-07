#!/usr/bin/env python3
"""Sign a native BOOT ELF with an existing enrolled signing identity."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

TEMPLATE=bytes.fromhex("4d5a0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000080000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000005045000064860100000000000000000000000000f00022000b020000000200000000000000000000001000000010000000004000000000000010000000020000000000000000000000000000000000000020000000020000000000000a0000000000100000000000001000000000000000001000000000000010000000000000000000001000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000002e746578740000004000000000100000000200000002000000000000000000000000000020000060000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000048b80300000000000080c30000000000494653322d454c462d53484132353621000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000")
def run(*args):
    subprocess.run(args,check=True)
def sign(payload,key,cert,output):
    with tempfile.TemporaryDirectory(prefix="boot-module-sign-") as tmp:
        t=Path(tmp); unsigned=t/"unsigned.efi"; signed=t/"signed.efi"
        digest=hashlib.sha256(payload).digest()
        image=bytearray(TEMPLATE);image[544:576]=digest
        unsigned.write_bytes(image)
        run("sbsign","--key",str(key),"--cert",str(cert),"--output",str(signed),str(unsigned))
        run("sbverify","--cert",str(cert),str(signed))
        sig=signed.read_bytes()
        if not 1040<=len(sig)<=65536 or len(sig)%8 or struct.unpack_from("<II",sig,296)!=(1024,len(sig)-1024):
            raise ValueError("unexpected PE signature layout")
        if sig[:216]!=image[:216] or sig[220:296]!=image[220:296] or sig[304:1024]!=image[304:1024]:
            raise ValueError("signer changed signed template")
        with output.open("xb") as stream:
            stream.write(payload+sig+b"IFSV2SIG"+struct.pack("<Q",len(sig)))
        print("Signed ELF SHA256:",digest.hex())

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("input",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--key",type=Path,required=True);p.add_argument("--cert",type=Path,required=True)
    a=p.parse_args()
    if a.output.exists() or a.input.resolve()==a.output.resolve():p.error("output must be new")
    with tempfile.TemporaryDirectory() as tmp:
        raw=Path(tmp)/"raw.so"
        run("objcopy","--dump-section",f".infiltrator_boot={raw}",str(a.input),os.devnull)
        src=raw if raw.exists() else a.input
        payload=src.read_bytes()
        if not 64<=len(payload)<=64*1024*1024-65552 or payload[:6]!=b"\x7fELF\x02\x01" or struct.unpack_from("<HH",payload,16)!=(3,62):
            p.error("not AMD64 ELF ET_DYN")
        if payload[-16:-8]==b"IFSV2SIG":p.error("already signed")
        symbols=subprocess.check_output(["readelf","--dyn-syms","--wide",str(src)],text=True)
        if not any(line.split()[-1:]==["infiltrator_filesystem_api_v2"] and " GLOBAL " in line and " UND " not in line for line in symbols.splitlines()):
            p.error("missing V2 export")
        cert=Path(tmp)/"cert.pem";der=Path(tmp)/"cert.der"
        if subprocess.run(["openssl","x509","-in",str(a.cert),"-out",str(cert)],capture_output=True).returncode:
            run("openssl","x509","-inform","DER","-in",str(a.cert),"-out",str(cert))
        run("openssl","x509","-in",str(cert),"-outform","DER","-out",str(der))
        result=subprocess.run(["mokutil","--test-key",str(der)],capture_output=True,text=True)
        if not re.search(r"\bis (?:already )?enrolled\b",result.stdout+" "+result.stderr,re.I):
            p.error("certificate is not confirmed enrolled")
        sign(payload,a.key,cert,a.output)
if __name__=="__main__":main()
