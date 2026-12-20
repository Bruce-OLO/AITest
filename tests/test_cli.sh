#!/bin/sh
# CLI contract tests for the snake executable. Runs without a TTY.

set -u

BIN="${1:-./build/snake}"
case "$BIN" in
    */*) ;;
    *) BIN="./$BIN" ;;
esac

if [ ! -x "$BIN" ]; then
    echo "test_cli.sh: executable not found or not executable: $BIN" >&2
    exit 1
fi

TMPDIR="$(mktemp -d 2>/dev/null || mktemp -d -t snake-cli)"
trap 'rm -rf "$TMPDIR"' EXIT HUP INT TERM

OUT="$TMPDIR/out"
ERR="$TMPDIR/err"
CHECKS=0
FAILURES=0

pass() {
    CHECKS=$((CHECKS + 1))
}

fail() {
    FAILURES=$((FAILURES + 1))
    echo "FAIL: $1"
}

has_timeout=0
if command -v timeout >/dev/null 2>&1; then
    has_timeout=1
fi

# Runs the binary with non-TTY stdin/stdout/stderr and checks the exit code.
run_case() {
    name="$1"
    expected="$2"
    shift 2
    if [ "$has_timeout" -eq 1 ]; then
        timeout 5 "$@" </dev/null >"$OUT" 2>"$ERR"
        status=$?
    else
        "$@" </dev/null >"$OUT" 2>"$ERR"
        status=$?
    fi
    if [ "$status" -ne "$expected" ]; then
        detail="$(head -c 200 "$ERR" 2>/dev/null)"
        fail "$name: expected exit $expected, got $status${detail:+ (stderr: $detail)}"
        return 1
    fi
    pass
    return 0
}

check_stdout_contains() {
    name="$1"
    needle="$2"
    if grep -F -q -- "$needle" "$OUT"; then
        pass
    else
        fail "$name: stdout missing '$needle'"
    fi
}

check_stderr_nonempty() {
    name="$1"
    if [ -s "$ERR" ]; then
        pass
    else
        fail "$name: expected a message on stderr"
    fi
}

check_stderr_empty() {
    name="$1"
    if [ -s "$ERR" ]; then
        fail "$name: expected empty stderr, got: $(head -c 200 "$ERR")"
    else
        pass
    fi
}

check_stdout_empty() {
    name="$1"
    if [ -s "$OUT" ]; then
        fail "$name: expected empty stdout, got: $(head -c 200 "$OUT")"
    else
        pass
    fi
}

# --help prints usage/controls/board/tick on stdout and exits 0.
if run_case "--help exit code" 0 "$BIN" --help; then
    check_stdout_contains "--help usage" "Usage:"
    check_stdout_contains "--help seed option" "--seed"
    check_stdout_contains "--help controls" "Arrows/WASD"
    check_stdout_contains "--help board size" "20 x 15"
    check_stdout_contains "--help tick" "150 ms"
    check_stdout_contains "--help pause key" "Pause / resume"
    check_stderr_empty "--help stderr"
fi

# Unknown options and malformed arguments exit 2, print to stderr, not stdout.
if run_case "unknown option" 2 "$BIN" --bogus; then
    check_stderr_nonempty "unknown option"
    check_stdout_empty "unknown option"
    if grep -F -q -- "Usage:" "$ERR"; then
        pass
    else
        fail "unknown option: stderr missing usage text"
    fi
fi

if run_case "positional argument" 2 "$BIN" game; then
    check_stderr_nonempty "positional argument"
    check_stdout_empty "positional argument"
fi

if run_case "missing seed value" 2 "$BIN" --seed; then
    check_stderr_nonempty "missing seed value"
    check_stdout_empty "missing seed value"
fi

if run_case "non-numeric seed" 2 "$BIN" --seed abc; then
    check_stderr_nonempty "non-numeric seed"
    check_stdout_empty "non-numeric seed"
fi

if run_case "negative seed" 2 "$BIN" --seed -1; then
    check_stderr_nonempty "negative seed"
fi

if run_case "empty seed" 2 "$BIN" --seed ""; then
    check_stderr_nonempty "empty seed"
fi

if run_case "overflow seed" 2 "$BIN" --seed 18446744073709551616; then
    check_stderr_nonempty "overflow seed"
fi

if run_case "help used as seed value" 2 "$BIN" --seed --help; then
    check_stderr_nonempty "help used as seed value"
fi

if run_case "invalid argument with help" 2 "$BIN" --help --bogus; then
    check_stderr_nonempty "invalid argument with help"
    check_stdout_empty "invalid argument with help"
fi

# Valid seeds (including 0 and uint64 max) parse fine and then fail the TTY
# check under redirection, which proves they are not rejected as CLI errors.
if run_case "seed zero non-tty" 1 "$BIN" --seed 0; then
    check_stderr_nonempty "seed zero non-tty"
    check_stdout_empty "seed zero non-tty"
fi

if run_case "max seed non-tty" 1 "$BIN" --seed 18446744073709551615; then
    check_stderr_nonempty "max seed non-tty"
fi

if run_case "repeated seed non-tty" 1 "$BIN" --seed 1 --seed 2; then
    check_stderr_nonempty "repeated seed non-tty"
fi

if run_case "no args non-tty" 1 "$BIN"; then
    check_stderr_nonempty "no args non-tty"
    check_stdout_empty "no args non-tty"
    # Must not hang: timeout would return 124, already caught above.
fi

if [ "$FAILURES" -ne 0 ]; then
    echo "test_cli.sh: $FAILURES failure(s), $CHECKS check(s) passed" >&2
    exit 1
fi
echo "test_cli.sh: all $CHECKS checks passed"
exit 0
