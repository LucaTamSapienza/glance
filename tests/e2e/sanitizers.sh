#!/bin/sh
# Print the -fsanitize list the compiler `$1` can actually run: address,undefined
# where an AddressSanitizer binary starts, undefined alone where it cannot. asan's
# runtime deadlocks during init on macOS 26 (its shadow-memory setup enumerates
# the dyld shared cache, which allocates and re-enters asan's own malloc
# interceptor on the init lock), so a hard-coded address sanitizer would hang the
# first test instead of running it; the probe is killed after 5 seconds.
cc=${1:-cc}
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
echo 'int main(void){return 0;}' > "$dir/p.c"
san=address,undefined
if "$cc" -fsanitize=address -o "$dir/p" "$dir/p.c" 2>/dev/null; then
    "$dir/p" & pp=$!
    ( sleep 5; kill -9 $pp 2>/dev/null ) & wd=$!
    if ! wait $pp 2>/dev/null; then
        san=undefined
        echo "make test: AddressSanitizer can't initialize here (known macOS 26 asan deadlock) -- using UBSan only" >&2
    fi
    kill -9 $wd 2>/dev/null || true
    wait $wd 2>/dev/null || true
else
    san=undefined
    echo "make test: AddressSanitizer unavailable -- using UBSan only" >&2
fi
echo "$san"
