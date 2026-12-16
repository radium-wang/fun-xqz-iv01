#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [ -x /opt/homebrew/opt/llvm/bin/lli ]; then
    PATH="/opt/homebrew/opt/llvm/bin:$PATH"
fi
for test in test_auto_display.c test_touch.c test_monitor.c; do
    clang -std=c11 -O0 -Wall -Wextra -Werror -pedantic -emit-llvm -c "$test" -o - | lli -
done
clang --target=arm-none-eabi -mcpu=cortex-m0plus -mthumb -Os -ffreestanding \
    -Wall -Wextra -Werror -pedantic -x c -c -o /dev/null - <<'C'
#include "monitor.h"
size_t start(struct xqz_monitor *m, const struct xqz_board *b)
{
    return xqz_usb_start(m, b);
}
void step(struct xqz_monitor *m, const struct xqz_board *b, struct xqz_inputs v, bool ready)
{
    xqz_tick(m, b, v, ready);
}
C
echo "PASS  Cortex-M0+ compile"
