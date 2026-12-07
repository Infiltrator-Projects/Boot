#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
openssl req -new -x509 -newkey rsa:2048 -nodes -days 1 -subj '/CN=BOOT test/' -keyout "$tmp/key.pem" -out "$tmp/cert.pem"
python3 - "$tmp" <<'PY'
import importlib.util
from pathlib import Path
import sys
spec=importlib.util.spec_from_file_location("signer","packaging/sign-filesystem-module.py")
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
t=Path(sys.argv[1]);m.sign(b"ELF test payload"*16,t/"key.pem",t/"cert.pem",t/"signed.so")
PY
cc -std=c11 -Wall -Wextra -Werror tests/common_v2_signed_test.c src/core/common_v2_elf.c -o "$tmp/test"
"$tmp/test" "$tmp/signed.so"
