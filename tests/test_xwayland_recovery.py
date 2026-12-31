#!/usr/bin/env python3
"""Drive the actual launcher against disposable X11 servers (no Wine or vehicle)."""
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import time


def wait_for(check, message, limit=12):
    deadline = time.monotonic() + limit
    while time.monotonic() < deadline:
        try:
            result = check()
            if result:
                return result
        except (FileNotFoundError, ConnectionError, TimeoutError, ValueError):
            pass
        time.sleep(0.05)
    raise AssertionError(message)


def test(host, xdisplay):
    if Path(f"/tmp/.X{xdisplay}-lock").exists() or Path(f"/tmp/.X11-unix/X{xdisplay}").exists():
        return 77
    if not os.environ.get("DISPLAY"):
        raise AssertionError("run under xvfb-run with primary display above :5")
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        sock = root / "host.sock"
        logpath = root / "host.log"
        fake = root / "fake-session.sh"
        fake.write_text('''#!/bin/sh
set -eu
x= outer= steam= game=
trap 'for p in "$game" "$steam" "$outer" "$x"; do if [ -n "$p" ]; then kill "$p" 2>/dev/null || :; wait "$p" 2>/dev/null || :; fi; done' EXIT
trap 'exit 0' TERM INT
Xvfb "$GPT_TEST_NESTED" -nolisten tcp & x=$!
hang=0
if [ -n "${GPT_TEST_HANG_FIRST:-}" ] && [ ! -s "$GPT_TEST_PIDS" ]; then hang=1; fi
# Simulate a detached-in-practice helper that outlives the group leader.
sh -c 'trap "" TERM; while :; do sleep 1; done' & helper=$!
printf '%s %s\\n' "$x" "$helper" >> "$GPT_TEST_PIDS"
for i in $(seq 1 50); do
    if DISPLAY="$GPT_TEST_NESTED" xwininfo -root >/dev/null 2>&1; then break; fi
    kill -0 "$x" || exit 1
    sleep .1
done
if [ "$hang" = 1 ]; then
    kill -STOP "$x"
else
    DISPLAY="$GPT_TEST_NESTED" xmessage -title Steam "Fake Steam" & steam=$!
    DISPLAY="$GPT_TEST_NESTED" xmessage -geometry 640x480+0+0 -title "Fake Game" "Fake Game" & game=$!
fi
xmessage -name gamescope -title gamescope "Fake compositor" & outer=$!
# Keep the fake compositor alive after the nested display disappears, so
# the launcher must handle I/O loss and shut down its own session group.
while :; do sleep 1; done
''')
        fake.chmod(0o700)
        pids = root / "nested-pids"
        env = dict(os.environ, GPT_TEST_NESTED=f":{xdisplay}", GPT_TEST_PIDS=str(pids))

        def ipc(command):
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as con:
                con.settimeout(0.5)
                con.connect(str(sock))
                con.sendall((command + "\n").encode())
                return con.recv(1024).decode()

        def session(n):
            ids = pids.read_text().splitlines()
            return tuple(map(int, ids[n - 1].split())) if len(ids) >= n else None

        def no_longer_running(pid):
            try:
                return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] == "Z"
            except FileNotFoundError:
                return True

        with logpath.open("w") as log:
            proc = subprocess.Popen([host, "--session-script", str(fake), "--sock", str(sock),
                                     "--steamapps", work, "--park-confirmed", "--idle"],
                                    stdout=log, stderr=log, env=env)
            try:
                def attached(n):
                    return logpath.read_text().count("xtst_ok=1") >= n and session(n)

                wait_for(lambda: "mode=side" in ipc("status"), "idle host did not start")
                assert "ERR wrong_session_or_game" in ipc("sleep prepare 0")
                assert not pids.exists(), "idle host started Steam automatically"
                assert "OK tab=steam" in ipc("tab steam")
                old, old_helper = wait_for(lambda: attached(1), "did not attach to fake nested display")
                assert "park=1" in ipc("status")
                assert "OK quality=native" in ipc("quality native")
                assert "quality=native target=1180x972" in ipc("quality status")
                assert "dxvk=--" in ipc("quality status")
                assert "OK quality=sharp" in ipc("quality sharp")
                assert "ERR invalid_quality" in ipc("quality unknown")
                assert "OK debug=1" in ipc("debug on")
                def hud_window():
                    tree = subprocess.check_output(["xwininfo", "-root", "-tree"], text=True)
                    return next((line.strip().split()[0] for line in tree.splitlines()
                                 if '"GamePlay performance HUD"' in line), None)
                hud = wait_for(hud_window, "HUD did not appear after enabling it")
                def mapped():
                    status = subprocess.check_output(["xwininfo", "-id", hud], text=True)
                    return "Map State: IsViewable" in status
                wait_for(mapped, "HUD not mapped")
                assert "OK debug=0" in ipc("debug off")
                wait_for(lambda: not mapped(), "HUD stayed visible")
                os.kill(old, signal.SIGTERM)
                new, helper = wait_for(lambda: attached(2), "auto restart did not attach")
                assert proc.poll() is None and new != old
                assert no_longer_running(old_helper), "old process group leaked a helper"
                assert "mode=side tab=steam park=0" in ipc("status")
                assert "DENIED not_parked" in ipc("mode full")

                def prop(kind, value):
                    atom = f"_GAMEPLAY_{kind}_V1"
                    subprocess.run(["xprop", "-root", "-f", atom, "32c", "-set", atom, value],
                                   check=True, stdout=subprocess.DEVNULL)

                prop("STATE", "1920, 1040, 1")  # stale or unsolicited state
                assert "mode=side" in ipc("status")
                assert "DENIED not_parked" in ipc("mode full")
                prop("STATE", "1180, 1020, 0")
                assert "OK pending=full" in ipc("mode full")
                assert "mode=side" in ipc("status")
                prop("MODE", "0")  # QtCar rejects the first request
                time.sleep(0.35)
                assert "mode=side" in ipc("status")
                assert "OK pending=full" in ipc("mode full")
                prop("STATE", "1920, 1040, 1")  # QtCar approves the next ordinary tap
                wait_for(lambda: "mode=full" in ipc("status"), "QtCar acknowledgement was ignored")
                for preset, size in [('smooth', '1152x624'), ('balanced', '1280x694'),
                                     ('sharp', '1440x780'), ('native', '1920x1040')]:
                    assert f'OK quality={preset}' in ipc(f'quality {preset}')
                    report = ipc('quality status')
                    assert f'target={size}' in report and 'view=1920x1040' in report, report
                    assert 'result=matched' not in report, report
                assert "OK pending=side" in ipc("mode side")
                prop("STATE", "1180, 1020, 0")
                wait_for(lambda: "mode=side" in ipc("status"), "QtCar did not restore side geometry")
                subprocess.run(["xprop", "-root", "-remove", "_GAMEPLAY_STATE_V1"], check=True)
                os.kill(new, signal.SIGTERM)
                wait_for(lambda: "showing manual Steam retry" in logpath.read_text(), "no retry limit")
                wait_for(lambda: "mode=side" in ipc("status"), "fallback did not restore the host")
                assert len(pids.read_text().splitlines()) == 2
                assert no_longer_running(helper), "failed session leaked a helper"
                assert "OK tab=steam" in ipc("tab steam")
                wait_for(lambda: attached(3), "manual restart did not attach")
                assert "OK closing" in ipc("close")
                assert proc.wait(8) == 0
                assert len(pids.read_text().splitlines()) == 3
                assert not sock.exists()
            except Exception:
                print(logpath.read_text(), file=sys.stderr)
                raise
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(6)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()

        pids.unlink()
        with logpath.open("w") as log:
            proc = subprocess.Popen([host, "--session-script", str(fake), "--sock", str(sock),
                                     "--steamapps", work], stdout=log, stderr=log,
                                    env=dict(env, GPT_TEST_HANG_FIRST="1"))
            try:
                wait_for(lambda: "nested X11 handshake timed out" in logpath.read_text(),
                         "hung X11 handshake did not time out")
                wait_for(lambda: "xtst_ok=1" in logpath.read_text() and session(2),
                         "hung session did not recover")
                assert "mode=side tab=steam park=0" in ipc("status")
                assert no_longer_running(session(1)[1]), "timed-out session leaked a helper"
                assert "OK closing" in ipc("close")
                assert proc.wait(8) == 0
            except Exception:
                print(logpath.read_text(), file=sys.stderr)
                raise
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(6)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()
    return 0


if __name__ == "__main__":
    sys.exit(test(str(Path(sys.argv[1]).resolve()), xdisplay=5))
