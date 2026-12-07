#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
common=${COMMON_INCLUDE_DIR:?canonical Common include directory}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cc -std=c11 -Wall -Wextra -Werror -I"$common" -ffreestanding -fno-builtin -fno-stack-protector -fno-tree-loop-distribute-patterns -mno-red-zone -c src/core/common_v2_module.c -o "$work/namespace.o"
test -z "$(nm -u "$work/namespace.o" | grep -v 'boot_v2_elf_contains' || true)"
# Instrument the implementation itself, not merely its test callers.
cc -std=c11 -Wall -Wextra -Werror -I"$common" -fsanitize=address,undefined -fno-pie -c src/core/common_v2_module.c -o "$work/namespace-sanitized.o"
cc -std=c11 -Wall -Wextra -Werror -I"$common" -fsanitize=address,undefined -fno-pie -c src/core/common_v2_elf.c -o "$work/elf-sanitized.o"
cc -std=c11 -Wall -Wextra -Werror -I"$common" -fsanitize=address,undefined -fno-pie -no-pie tests/common_v2_namespace_test.c "$work/namespace-sanitized.o" "$work/elf-sanitized.o" -o "$work/test"
cc -std=c11 -Wall -Wextra -Werror -I"$common" -fsanitize=address,undefined -fno-pie -no-pie tests/common_v2_path_test.c "$work/namespace-sanitized.o" "$work/elf-sanitized.o" -o "$work/path-test"
"$work/path-test"
"$work/test"
