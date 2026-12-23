#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -f "$out/faults"; rmdir "$out"' EXIT
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Itest/host -Isrc \
    src/ConfigStore.cpp src/ConfigService.cpp src/Guard.cpp src/ConfigMigration.cpp \
    test/host/faults.cpp -o "$out/faults"
"$out/faults"
