#!/usr/bin/env python3
"""Optional PTY smoke tests for the snake game.

Uses only the Python 3 standard library. Run from the repository root:

    python3 tests/pty_smoke.py ./build/snake
"""

import errno
import fcntl
import os
import pty
import re
import select
import signal
import struct
import subprocess
import sys
import termios
import time

TIMEOUT = 5.0
ANSI_PATTERN = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def set_winsize(fd, rows, cols):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))


class PtySession:
    def __init__(self, argv, rows=24, cols=80):
        master, slave = pty.openpty()
        set_winsize(slave, rows, cols)
        pid = os.fork()
        if pid == 0:
            try:
                os.close(master)
                os.setsid()
                fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
                os.dup2(slave, 0)
                os.dup2(slave, 1)
                os.dup2(slave, 2)
                if slave > 2:
                    os.close(slave)
                os.execv(argv[0], argv)
            except BaseException:
                os._exit(127)
        os.close(slave)
        self.master = master
        self.pid = pid
        self.buffer = b""
        self.closed = False
        self._status = None

    def resize(self, rows, cols):
        set_winsize(self.master, rows, cols)

    def send(self, data):
        if isinstance(data, str):
            data = data.encode("ascii")
        os.write(self.master, data)

    def mark(self):
        return len(self.buffer)

    def _read_available(self, timeout):
        try:
            ready, _, _ = select.select([self.master], [], [], timeout)
        except InterruptedError:
            return False
        if not ready:
            return False
        try:
            chunk = os.read(self.master, 65536)
        except OSError as exc:
            if exc.errno == errno.EIO:
                self.closed = True
                return False
            raise
        if not chunk:
            self.closed = True
            return False
        self.buffer += chunk
        return True

    def wait_for(self, patterns, start=0, timeout=TIMEOUT):
        if isinstance(patterns, (bytes, str)):
            patterns = [patterns]
        encoded = [
            p.encode("ascii") if isinstance(p, str) else p for p in patterns
        ]
        deadline = time.time() + timeout
        while True:
            haystack = self.buffer[start:]
            if all(p in haystack for p in encoded):
                return True
            remaining = deadline - time.time()
            if remaining <= 0:
                return False
            self._read_available(min(0.05, remaining))
            if self.closed:
                haystack = self.buffer[start:]
                return all(p in haystack for p in encoded)

    def require(self, patterns, start=0, timeout=TIMEOUT, label=""):
        if not self.wait_for(patterns, start=start, timeout=timeout):
            if isinstance(patterns, (bytes, str)):
                patterns = [patterns]
            tail = self.buffer[max(start, len(self.buffer) - 400):]
            raise AssertionError(
                f"timeout waiting for {patterns!r}{' (' + label + ')' if label else ''}; "
                f"output tail={tail!r}"
            )

    def collect_for(self, duration):
        start = len(self.buffer)
        deadline = time.time() + duration
        while not self.closed:
            remaining = deadline - time.time()
            if remaining <= 0:
                break
            self._read_available(min(0.05, remaining))
        return self.buffer[start:]

    def wait(self, timeout=TIMEOUT):
        deadline = time.time() + timeout
        while self._status is None:
            try:
                pid, status = os.waitpid(self.pid, os.WNOHANG)
            except ChildProcessError:
                self._status = 0
                break
            if pid == self.pid:
                self._status = status
                break
            if time.time() >= deadline:
                return None
            time.sleep(0.02)
        # Drain any trailing output after exit.
        end = time.time() + 0.4
        while time.time() < end:
            self._read_available(0.02)
            if self.closed:
                break
        return self._exit_code()

    def _exit_code(self):
        if self._status is None:
            return None
        if os.WIFEXITED(self._status):
            return os.WEXITSTATUS(self._status)
        if os.WIFSIGNALED(self._status):
            return 128 + os.WTERMSIG(self._status)
        return -1

    def terminate(self):
        if self._status is None:
            try:
                os.kill(self.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            try:
                os.waitpid(self.pid, 0)
            except ChildProcessError:
                pass
            self._status = 0
        try:
            os.close(self.master)
        except OSError:
            pass


class Spawned:
    def __init__(self, session):
        self.session = session

    def __enter__(self):
        return self.session

    def __exit__(self, exc_type, exc, tb):
        if exc_type is not None:
            tail = self.session.buffer[-500:]
            print(f"  last output={tail!r}")
        self.session.terminate()
        return False


def spawn(exe, rows=24, cols=80, args=("--seed", "1")):
    return Spawned(PtySession([exe] + list(args), rows, cols))


def termios_flags(fd):
    attrs = termios.tcgetattr(fd)
    lflag = attrs[3]
    return bool(lflag & termios.ECHO), bool(lflag & termios.ICANON)


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def board_rows(data):
    text = ANSI_PATTERN.sub("", data.decode("latin-1"))
    rows = []
    for line in text.replace("\r", "").split("\n"):
        if len(line) == 22 and line.startswith("|") and line.endswith("|"):
            rows.append(line)
    return rows


def last_board(data):
    rows = board_rows(data)
    require(len(rows) >= 15, f"expected 15 board rows, got {len(rows)}")
    return rows[-15:]


def assert_initial_board(data):
    rows = last_board(data)
    joined = "".join(rows)
    require(joined.count("@") == 1, f"expected exactly one head, got {joined.count('@')}")
    require(joined.count("o") == 2, f"expected two body segments, got {joined.count('o')}")
    require(joined.count("*") == 1, f"expected exactly one food, got {joined.count('*')}")
    require(rows[7][1 + 11] == "@", "head should start at column 12 (0-based 11), row 8")
    require(rows[7][1 + 10] == "o", "first body segment should start at column 11")
    require(rows[7][1 + 9] == "o", "second body segment should start at column 10")


CLEANUP_SEQUENCES = ("\x1b[0m", "\x1b[?25h", "\x1b[?1049l")


def check_cleanup_and_termios(session, start=0, label=""):
    tail = session.buffer[start:]
    for seq in CLEANUP_SEQUENCES:
        require(seq.encode("ascii") in tail,
                f"{label}: missing cleanup sequence {seq!r}")
    echo, icanon = termios_flags(session.master)
    require(echo, f"{label}: ECHO was not restored")
    require(icanon, f"{label}: ICANON was not restored")


def test_initial_movement_restart_quit(exe):
    with spawn(exe) as session:
        session.require(["State: READY", "Press Enter or Space to start."], label="ready screen")
        buffer = session.buffer
        for needle in ("Snake C++", "Score: 0", "Length: 3", "READY",
                       "+--------------------+", "Legend: @ head  o body  * food"):
            require(needle in buffer.decode("latin-1"),
                    f"initial screen missing {needle!r}")
        assert_initial_board(buffer)

        echo, icanon = termios_flags(session.master)
        require(not echo and not icanon,
                "game should run with ECHO and ICANON disabled")

        session.collect_for(0.12)  # Drain trailing frame bytes.
        idle = session.collect_for(0.45)
        require(idle == b"", f"Ready screen changed while idle: {idle[:120]!r}")

        start = session.mark()
        session.send("\r")
        session.require(["State: RUNNING"], start=start, timeout=2.0, label="start")

        session.require(["GAME OVER", "Final score:", "State: LOST",
                         "Controls: R restart | Q quit"],
                        start=start, timeout=4.0, label="hit right wall")

        restart = session.mark()
        session.send("r")
        session.require(["State: READY", "Score: 0", "Length: 3",
                         "Press Enter or Space to start."],
                        start=restart, timeout=2.0, label="restart")
        assert_initial_board(session.buffer[restart:])

        quit_mark = session.mark()
        session.send("q")
        exit_code = session.wait(2.0)
        require(exit_code == 0, f"expected exit code 0 after Q, got {exit_code}")
        check_cleanup_and_termios(session, start=quit_mark, label="Q exit")


def test_pause_resume_quit(exe):
    with spawn(exe) as session:
        session.require("State: READY", label="ready")
        start = session.mark()
        session.send("\r")
        session.require("State: RUNNING", start=start, timeout=2.0, label="start")

        pause_mark = session.mark()
        session.send("p")
        session.require(["State: PAUSED", "*** PAUSED ***", "Controls: P resume | Q quit"],
                        start=pause_mark, timeout=2.0, label="pause")

        session.collect_for(0.12)
        quiet = session.collect_for(0.6)
        require(quiet == b"", f"output while paused: {quiet[:120]!r}")

        resume_mark = session.mark()
        session.send("p")
        session.require("State: RUNNING", start=resume_mark, timeout=2.0, label="resume")
        resumed = session.collect_for(0.45)
        require(len(resumed) > 0, "expected redraw/movement after resuming")

        pause2 = session.mark()
        session.send("p")
        session.require("State: PAUSED", start=pause2, timeout=2.0, label="pause again")

        quit_mark = session.mark()
        session.send("q")
        exit_code = session.wait(2.0)
        require(exit_code == 0, f"expected exit code 0 after pause+Q, got {exit_code}")
        check_cleanup_and_termios(session, start=quit_mark, label="pause Q exit")


def test_ctrl_c_and_sigterm(exe):
    with spawn(exe) as session:
        session.require("State: READY", label="ready before ctrl-c")
        mark = session.mark()
        session.send(b"\x03")
        exit_code = session.wait(2.0)
        require(exit_code == 130, f"expected exit code 130 after Ctrl+C, got {exit_code}")
        check_cleanup_and_termios(session, start=mark, label="Ctrl+C exit")

    with spawn(exe) as session:
        session.require("State: READY", label="ready before sigterm")
        mark = session.mark()
        os.kill(session.pid, signal.SIGTERM)
        exit_code = session.wait(2.0)
        require(exit_code == 143, f"expected exit code 143 after SIGTERM, got {exit_code}")
        check_cleanup_and_termios(session, start=mark, label="SIGTERM exit")


def test_flow_control_ctrl_s(exe):
    with spawn(exe) as session:
        session.require("State: READY", label="ready before ctrl-s")
        start = session.mark()
        session.send("\r")
        session.require("State: RUNNING", start=start, timeout=2.0, label="start")
        # Ctrl+S is terminal flow control (XOFF). Raw mode must disable IXON
        # so output keeps flowing and Q can still quit promptly.
        session.send(b"\x13")
        output = session.collect_for(1.0)
        require(len(output) > 0, "output stopped after Ctrl+S (IXON still enabled?)")
        quiet_mark = session.mark()
        session.send("q")
        exit_code = session.wait(2.0)
        require(exit_code == 0,
                f"expected exit code 0 after Ctrl+S then Q, got {exit_code}")
        check_cleanup_and_termios(session, start=quiet_mark,
                                  label="flow-control Q exit")


def test_seed_reproducibility(exe):
    boards = []
    for _ in range(2):
        with spawn(exe, args=("--seed", "4242")) as session:
            session.require(["State: READY", "Press Enter or Space to start."],
                            label="seed run ready")
            boards.append(last_board(session.buffer))
            quit_mark = session.mark()
            session.send("q")
            exit_code = session.wait(2.0)
            require(exit_code == 0,
                    f"expected exit code 0 in seed run, got {exit_code}")
            check_cleanup_and_termios(session, start=quit_mark,
                                      label="seed run Q exit")
    require(boards[0] == boards[1],
            "same --seed should produce the same initial board and food")


def test_non_tty_and_small_terminal(exe):
    result = subprocess.run(
        [exe, "--seed", "1"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=3,
        check=False,
    )
    require(result.returncode != 0,
            f"non-TTY startup should fail, got exit {result.returncode}")
    require(len(result.stderr) > 0, "non-TTY startup should print an error to stderr")
    require(result.stdout == b"", "non-TTY startup should not print the board to stdout")

    with spawn(exe, rows=10, cols=40) as session:
        session.require("too small", timeout=2.0, label="small terminal")
        exit_code = session.wait(2.0)
        require(exit_code is not None and exit_code != 0,
                f"small terminal should exit non-zero, got {exit_code}")
        require("Snake C++" not in session.buffer.decode("latin-1"),
                "small terminal should not draw the game board")
        echo, icanon = termios_flags(session.master)
        require(echo and icanon,
                "small terminal startup must not change terminal modes")


def test_runtime_resize(exe):
    with spawn(exe) as session:
        session.require("State: READY", label="ready")
        start = session.mark()
        session.send("\r")
        session.require("State: RUNNING", start=start, timeout=2.0, label="start")

        shrink = session.mark()
        session.resize(20, 60)
        if not session.wait_for("Terminal too small", start=shrink, timeout=1.0):
            os.kill(session.pid, signal.SIGWINCH)
        session.require("Terminal too small", start=shrink, timeout=2.0, label="shrink")

        session.collect_for(0.12)
        quiet = session.collect_for(0.5)
        require(quiet == b"", f"output flood while too small: {quiet[:120]!r}")
        try:
            os.kill(session.pid, 0)
        except ProcessLookupError:
            raise AssertionError("process exited unexpectedly on shrink")

        grow = session.mark()
        session.resize(24, 80)
        if not session.wait_for("State: RUNNING", start=grow, timeout=1.0):
            os.kill(session.pid, signal.SIGWINCH)
        session.require(["State: RUNNING", "Snake C++"],
                        start=grow, timeout=2.0, label="grow")

        quit_mark = session.mark()
        session.send("q")
        exit_code = session.wait(2.0)
        require(exit_code == 0, f"expected exit code 0 after resize+Q, got {exit_code}")
        check_cleanup_and_termios(session, start=quit_mark, label="resize Q exit")


def main():
    if len(sys.argv) != 2:
        print("usage: pty_smoke.py <path-to-snake>", file=sys.stderr)
        return 2
    exe = os.path.abspath(sys.argv[1])
    if not os.access(exe, os.X_OK):
        print(f"pty_smoke.py: not executable: {exe}", file=sys.stderr)
        return 2

    scenarios = [
        ("initial-movement-restart-quit", test_initial_movement_restart_quit),
        ("pause-resume-quit", test_pause_resume_quit),
        ("ctrl-c-and-sigterm", test_ctrl_c_and_sigterm),
        ("flow-control-ctrl-s", test_flow_control_ctrl_s),
        ("seed-reproducibility", test_seed_reproducibility),
        ("non-tty-and-small-terminal", test_non_tty_and_small_terminal),
        ("runtime-resize", test_runtime_resize),
    ]

    failures = 0
    for name, fn in scenarios:
        try:
            fn(exe)
            print(f"PASS {name}")
        except AssertionError as exc:
            failures += 1
            print(f"FAIL {name}: {exc}")
        except Exception as exc:  # noqa: BLE001 - report unexpected errors clearly
            failures += 1
            print(f"ERROR {name}: {type(exc).__name__}: {exc}")

    if failures:
        print(f"pty_smoke: {failures} scenario(s) failed")
        return 1
    print("pty_smoke: all scenarios passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
