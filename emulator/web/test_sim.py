#!/usr/bin/env python3
"""Check every demo screen of the web simulator.

For each entry in screens.json: the PC build runs it, it draws something, a
second run gives the same pixels, no popup is left over it, and no two entries
give the same screen (a key script that stopped working would show the screen it
started from). If the
browser build exists, its pixels must match the PC build's.
"""
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
SHOTS = HERE / "build/shots"
SIM_JS = HERE / "build/site/sim.js"
SIZE = 320 * 240 * 3


def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=60)
    if r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))}: {r.stderr.strip()[-300:]}")
    return r


def pixels(path):
    data = path.read_bytes()[-SIZE:]
    assert len(data) == SIZE, f"{path} is short"
    return data


def popup_left(px):
    """The scope popup's orange border, seconds after the last key."""
    row = [px[(102 * 320 + x) * 3:][:3] for x in range(62, 258)]
    return all(r > 200 and 100 < g < 190 and b < 60 for r, g, b in row)


def text_rows(*args):
    r = run([SHOTS, "texts", *args])
    return [json.loads(line) for line in r.stdout.splitlines() if line.startswith("{")]


def pixel(px, x, y):
    i = (y * 320 + x) * 3
    return tuple(px[i:i + 3])


def check_power(tmp):
    bad = []
    rows = text_rows("power")
    hold = next((t for t in rows if t["en"] == "Hold to power off"), None)
    if not hold or hold["font"] != 1 or hold["w"] > hold["room"]:
        bad.append("POWER-hold text missing or clipped")
    if not any(t["en"] == "3" and t["font"] == 2 and 80 <= t["y"] < 160 for t in rows):
        bad.append("POWER-hold countdown missing")

    translated = "Translated POWER hold message with a longer title"
    rows = text_rows("translate=Hold to power off=>" + translated, "power")
    hold = next((t for t in rows if t["en"] == "Hold to power off"), None)
    if not hold or hold["font"] != 0 or hold["w"] >= hold["room"]:
        bad.append("long translation did not fall back to a fitting font")

    rows = text_rows("auto-off=warn")
    for text in ("Auto power-off", "Press any key to stay on"):
        row = next((t for t in rows if t["en"] == text), None)
        if not row or row["w"] > row["room"]:
            bad.append(f"auto-off text missing or clipped: {text}")
    if not any(t["en"] == "%lu" and t["font"] == 2 and t["args"] for t in rows):
        bad.append("auto-off countdown missing")

    path = tmp / "power-high-contrast.ppm"
    run([SHOTS, path, "theme=2", "auto-off=warn"])
    px = pixels(path)
    if pixel(px, 60, 80) != (0, 0, 255) or pixel(px, 61, 81) != (255, 255, 255):
        bad.append("High Contrast popup does not use theme colors")

    for name, args, expected in (
        ("power-off", ("power",), "off=1"),
        ("power-cancel", ("power", "hold=100"), "off=0"),
        ("auto-off-now", ("auto-off=now",), "off=1"),
    ):
        r = run([SHOTS, tmp / (name + ".ppm"), *args])
        if expected not in r.stdout:
            bad.append(f"{name}: expected {expected}")

    r = run([SHOTS, tmp / "auto-off-paused.ppm", "auto-off=paused"])
    if "off=0" not in r.stdout:
        bad.append("USB did not pause auto-off")
    return bad


def screen_rows(keys):
    r = subprocess.run([str(SHOTS), "texts", *keys], capture_output=True, text=True, timeout=60)
    if r.returncode:
        raise RuntimeError(f"{' '.join(keys)}: {r.stderr.strip()}")
    first = r.stdout.split("\n\n", 1)[0]
    return [json.loads(line) for line in first.splitlines() if line.startswith("{")]


def channel_event_checks():
    bad = []
    for key, number in (("ch1", "1"), ("ch2", "2")):
        cases = (
            (1, ("CH%u selected", "CH%u on"), f"CH{number} Coupling"),
            (2, ("CH%u off",), None),
            (3, ("CH%u on",), f"CH{number} Coupling"),
        )
        for presses, popup_names, menu_label in cases:
            try:
                rows = screen_rows([key] * presses)
            except RuntimeError as exc:
                bad.append(f"{key} x{presses}: {exc}")
                continue
            labels = {row.get("en") for row in rows}
            popups = {(row.get("en"), row.get("args")) for row in rows}
            if not any((name, number) in popups for name in popup_names):
                bad.append(f"{key} x{presses}: missing expected channel popup")
            if menu_label is None:
                if "CH1 Coupling" in labels or "CH2 Coupling" in labels:
                    bad.append(f"{key} x{presses}: channel menu did not close")
            elif menu_label not in labels:
                bad.append(f"{key} x{presses}: missing {menu_label}")
    return bad


def check(screen, tmp):
    keys, sid = screen["keys"].split(), screen["id"]
    try:
        for n in "ab":
            run([SHOTS, tmp / f"{sid}.{n}.ppm", *keys])
        a, b = (pixels(tmp / f"{sid}.{n}.ppm") for n in "ab")
        web = None
        if SIM_JS.exists():
            run(["node", HERE / "render.mjs", SIM_JS, tmp / f"{sid}.rgb", *keys])
            web = pixels(tmp / f"{sid}.rgb")
    except (RuntimeError, subprocess.TimeoutExpired, AssertionError) as e:
        return sid, None, [str(e)]
    bad = []
    if len({a[i:i + 3] for i in range(0, SIZE, 3)}) < 4:
        bad.append("nearly blank")
    if popup_left(a):
        bad.append("a popup never went away")
    if a != b:
        bad.append("two runs differ")
    if web is not None and web != a:
        n = sum(a[i:i + 3] != web[i:i + 3] for i in range(0, SIZE, 3))
        bad.append(f"browser build differs in {n} pixels")
    return sid, a, bad


def check_menu(tmp):
    cases = [
        (("menu",), 1, 0, "short MENU enters Meter"),
        (("menu", "menu", "menu"), 0, 0, "short MENU skips Settings"),
        (("menu_hold",), 3, 0, "held MENU opens Settings"),
        (("menu", "menu_hold"), 3, 0, "hold does not also short-cycle"),
        (("menu_hold", "menu"), 0, 0, "short MENU leaves Settings for Scope"),
        (("menu_hold", "ok"), 3, 1, "OK enters a Settings sub-menu"),
        (("menu_hold", "ok", "menu_hold"), 3, 0, "held MENU returns to top-level Settings"),
    ]
    failed = 0
    for keys, want, want_depth, label in cases:
        try:
            r = run([SHOTS, tmp / "menu.ppm", *keys])
            match = re.search(r"\bmode=(\d+)\b.*\bdepth=(\d+)\b", r.stdout)
            if not match:
                raise RuntimeError("missing mode/depth in shots output")
            got, got_depth = (int(v) for v in match.groups())
        except (RuntimeError, subprocess.TimeoutExpired, ValueError) as e:
            print(f"FAIL {label}: {e}")
            failed += 1
            continue
        if got != want or got_depth != want_depth:
            print(f"FAIL {label}: mode {got}, depth {got_depth}; expected mode {want}, depth {want_depth}")
            failed += 1
        else:
            print(f"ok   {label}")
    return failed


def screen_texts(keys):
    r = run([SHOTS, "texts", *keys])
    blocks = [block for block in r.stdout.split("\n\n") if block.strip()]
    if not blocks:
        raise RuntimeError("simulator returned no text")
    return [json.loads(line) for line in blocks[-1].splitlines() if line.strip()]


def selected_row(rows):
    markers = [row for row in rows if row.get("en") == ">"]
    if len(markers) != 1:
        return None
    marker = markers[0]
    row = sorted((row for row in rows
                  if row["y"] == marker["y"] and row["x"] > marker["x"]),
                 key=lambda row: row["x"])
    if not row:
        return None
    return marker, row[0]["en"], row[1]["en"] if len(row) > 1 else None


def check_osc_settings_navigation():
    keys = ["menu_hold", "ok"]
    seen_states = set()
    softkeys = None
    bad = []
    try:
        while True:
            rows = screen_texts(keys)
            labels = {row.get("en") for row in rows}
            for label in ("Trigger Mode", "Trigger Edge",
                          "CH1 Coupling", "CH1 Probe", "CH1 20M Limit",
                          "CH2 Coupling", "CH2 Probe", "CH2 20M Limit"):
                if label in labels:
                    bad.append(f"{label} is still drawn")
            selected = selected_row(rows)
            if selected is None:
                bad.append("could not identify the selected menu row")
                break
            marker, label, value = selected
            state = (marker["x"], marker["y"], label)
            if state in seen_states:
                break
            seen_states.add(state)
            if label == "Softkeys" and softkeys is None:
                softkeys = (list(keys), value)
            keys.append("down")
        if softkeys is None:
            bad.append("Softkeys row is not reachable")
        else:
            path, before = softkeys
            after = selected_row(screen_texts(path + ["right"]))
            if after is None or after[1] != "Softkeys":
                bad.append("Softkeys selection did not survive RIGHT")
            elif after[2] == before:
                bad.append("RIGHT did not change the Softkeys value")
            after_ok = selected_row(screen_texts(path + ["ok"]))
            if after_ok is None or after_ok[1] != "Softkeys" or after_ok[2] == before:
                bad.append("OK did not change the Softkeys value")
    except (RuntimeError, subprocess.TimeoutExpired, AssertionError, KeyError, json.JSONDecodeError) as e:
        bad.append(str(e))
    return bad


def main():
    screens = json.loads((HERE / "screens.json").read_text())
    failed, seen = 0, {}
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(6) as pool:
        menu_failed = check_menu(Path(t))
        for sid, px, bad in pool.map(lambda s: check(s, Path(t)), screens):
            if px is not None and px in seen:
                bad.append(f"same picture as {seen[px]}")
            seen.setdefault(px, sid)
            print(f"{'FAIL' if bad else 'ok  '} {sid}{': ' + '; '.join(bad) if bad else ''}")
            failed += bool(bad)
        try:
            power_bad = check_power(Path(t))
        except (RuntimeError, subprocess.TimeoutExpired, AssertionError) as e:
            power_bad = [str(e)]
        print(f"{'FAIL' if power_bad else 'ok  '} power-popups"
              f"{': ' + '; '.join(power_bad) if power_bad else ''}")
        try:
            channel_bad = channel_event_checks()
        except (RuntimeError, subprocess.TimeoutExpired, AssertionError) as e:
            channel_bad = [str(e)]
        print(f"{'FAIL' if channel_bad else 'ok  '} channel-events"
              f"{': ' + '; '.join(channel_bad) if channel_bad else ''}")
    nav_bad = check_osc_settings_navigation()
    print(f"{'FAIL' if nav_bad else 'ok  '} settings-osc-navigation"
          f"{': ' + '; '.join(nav_bad) if nav_bad else ''}")
    print(f"{len(screens) - failed}/{len(screens)} screens pass; browser build "
          f"{'compared' if SIM_JS.exists() else 'NOT BUILT, not compared'}; "
          f"MENU checks {'pass' if not menu_failed else 'FAIL'}; "
          f"power checks {'pass' if not power_bad else 'FAIL'}; "
          f"channel checks {'pass' if not channel_bad else 'FAIL'}; "
          f"settings navigation {'pass' if not nav_bad else 'FAIL'}")
    return bool(failed or menu_failed or power_bad or channel_bad or nav_bad)


if __name__ == "__main__":
    sys.exit(main())
