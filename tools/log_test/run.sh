#!/bin/sh
# run.sh: builds log_test.c and prints the crashlog.txt it writes
set -e
T=$(cd "$(dirname "$0")" && pwd)
O=${1:-/tmp/sm63log}
rm -rf "$O" && mkdir -p "$O/sdmc:"
gcc -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -I"$T/../bench/fake" -I"$T/../../source" -I"$T/../../include" -o "$O/log_test" "$T/log_test.c" -lm
cd "$O" && ASAN_OPTIONS=detect_leaks=0 ./log_test && cat "sdmc:/3ds/sm63_3ds/crashlog.txt"
