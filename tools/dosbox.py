#!/usr/bin/env python3
"""Run or verify RETALC.EXE with the pinned DOSBox-X."""

import argparse
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple


REPOSITORY = Path(__file__).resolve().parents[1]
CONFIG = REPOSITORY / "tools" / "dosbox-x.conf"
LOCK = REPOSITORY / "emulator.lock"
NORMAL_TARGET = REPOSITORY / "build" / "RETALC.EXE"
DEBUG_TARGET = REPOSITORY / "build" / "debug" / "RETALC.EXE"
FLIGHT_PROFILE_TARGET = REPOSITORY / "build" / "FLTPROF.EXE"
VIDEO_TARGET = REPOSITORY / "build" / "tests" / "VIDSMOKE.EXE"
IRQ_TARGET = REPOSITORY / "build" / "tests" / "IRQSMOKE.EXE"
MENU_FLOW_TEST_TARGET = REPOSITORY / "build" / "tests" / "MENUTEST.EXE"
TITLE_FLOW_TEST_TARGET = REPOSITORY / "build" / "tests" / "MAINTEST.EXE"
PLATFORM_MARKER = "retal-c platform ready; startup state restored"
MENU_FLOW_MARKER = "retal-c menu flow passed"
TITLE_FLOW_MARKER = "retal-c title flow passed"

TestSpec = Tuple[str, Path, str]
SMOKE_TESTS: Sequence[TestSpec] = (
    (
        "RES",
        REPOSITORY / "build" / "tests" / "RESTEST.EXE",
        "retal-c resource tests passed",
    ),
    (
        "VGA",
        REPOSITORY / "build" / "tests" / "VGATEST.EXE",
        "retal-c vga adapter tests passed",
    ),
    (
        "DISP",
        REPOSITORY / "build" / "tests" / "VIDTEST.EXE",
        "retal-c video tests passed",
    ),
    ("VID", VIDEO_TARGET, "retal-c video smoke passed"),
    (
        "INP",
        REPOSITORY / "build" / "tests" / "INPTEST.EXE",
        "retal-c input tests passed",
    ),
    ("IRQ", IRQ_TARGET, "retal-c IRQ smoke passed"),
    (
        "TEXT",
        REPOSITORY / "build" / "tests" / "TEXTTEST.EXE",
        "retal-c text tests passed",
    ),
    (
        "PIL",
        REPOSITORY / "build" / "tests" / "PILOTEST.EXE",
        "retal-c pilot tests passed",
    ),
    (
        "PILDOS",
        REPOSITORY / "build" / "tests" / "PILDOS.EXE",
        "retal-c pilot DOS tests passed",
    ),
    (
        "ARM",
        REPOSITORY / "build" / "tests" / "ARMTEST.EXE",
        "retal-c armament tests passed",
    ),
    (
        "CAMP",
        REPOSITORY / "build" / "tests" / "CAMPTEST.EXE",
        "retal-c campaign tests passed",
    ),
    (
        "REND",
        REPOSITORY / "build" / "tests" / "RENDTEST.EXE",
        "retal-c render3d tests passed",
    ),
    (
        "OBJ",
        REPOSITORY / "build" / "tests" / "OBJTEST.EXE",
        "retal-c objects tests passed",
    ),
    (
        "VIEW",
        REPOSITORY / "build" / "tests" / "VIEWTEST.EXE",
        "retal-c view tests passed",
    ),
    (
        "FRAME",
        REPOSITORY / "build" / "tests" / "FRAMETST.EXE",
        "retal-c frame tests passed",
    ),
    (
        "COCK",
        REPOSITORY / "build" / "tests" / "COCKTEST.EXE",
        "retal-c cockpit tests passed",
    ),
    (
        "COMBAT",
        REPOSITORY / "build" / "tests" / "COMBTEST.EXE",
        "retal-c combat tests passed",
    ),
    (
        "PLAYER",
        REPOSITORY / "build" / "tests" / "PLAYTEST.EXE",
        "retal-c player tests passed",
    ),
)


# A silent run is a few seconds of DOS work. One that hangs, for example on the
# host's display, is killed.
SILENT_TIMEOUT_SEC = 15.0


def silent_timeout_sec() -> float:
    configured = os.environ.get("RETAL_DOSBOX_TIMEOUT")
    if not configured:
        return SILENT_TIMEOUT_SEC
    return float(configured)


def silent_emulator_env() -> Dict[str, str]:
    env = os.environ.copy()
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    return env


def run_silent_emulator(
    command: Sequence[str], timeout_sec: Optional[float] = None
) -> "subprocess.CompletedProcess[str]":
    if timeout_sec is None:
        timeout_sec = silent_timeout_sec()
    try:
        return subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            env=silent_emulator_env(),
            timeout=timeout_sec,
        )
    except subprocess.TimeoutExpired as exc:
        raise SystemExit(
            f"DOSBox-X exceeded {timeout_sec:.0f}s; silent smoke is expected "
            "to finish in a few seconds"
        ) from exc


def main_checkout() -> Path:
    """The main working tree. Equals REPOSITORY unless this is a worktree.

    What lies beside the main working tree need not lie beside a linked one.
    The common repository directory always belongs to the main working tree.
    """
    try:
        result = subprocess.run(
            ["git", "-C", str(REPOSITORY), "rev-parse", "--git-common-dir"],
            check=False, capture_output=True, text=True, timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return REPOSITORY
    common = result.stdout.strip()
    if result.returncode != 0 or not common:
        return REPOSITORY
    return (REPOSITORY / common).resolve().parent


def find_dosbox_x() -> str:
    """Locate the configured executable without starting it."""
    configured = os.environ.get("DOSBOX_X")
    executable = configured
    if not executable:
        # Look beside the main checkout too, for a linked worktree.
        for root in (REPOSITORY, main_checkout()):
            sibling = root.parent / "dosbox-x" / "dosbox-x"
            if sibling.is_file():
                executable = str(sibling)
                break
    if not executable:
        executable = shutil.which("dosbox-x")
    if not executable:
        raise SystemExit(
            "DOSBox-X was not found at ../dosbox-x/dosbox-x on this checkout "
            "or the main one, nor on PATH; install the pinned version or set "
            "DOSBOX_X"
        )

    return executable


def resolve_dosbox_x() -> str:
    executable = find_dosbox_x()
    lock = json.loads(LOCK.read_text(encoding="utf-8"))
    result = run_silent_emulator([executable, "-version"], timeout_sec=5.0)
    observed = result.stdout + result.stderr
    expected = [
        f"DOSBox-X version {build['version']}" for build in lock["builds"].values()
    ]
    if not any(version in observed for version in expected):
        raise SystemExit(
            f"{executable}: expected one of {expected!r}; use a version in emulator.lock"
        )
    return executable


def require_file(path: Path, description: str) -> None:
    if not path.is_file():
        raise SystemExit(f"{description} not found at {path}; build it first")


def mount_command(drive: str, path: Path, read_only: bool = False) -> str:
    resolved = str(path.resolve())
    if '"' in resolved:
        raise SystemExit(f'DOSBox-X cannot mount a path containing a quote: {resolved}')
    command = f'MOUNT {drive} "{resolved}"'
    if read_only:
        command += " -RO"
    return command


def original_path() -> Path:
    configured = os.environ.get("RETAL_ORIGINAL")
    if configured:
        return Path(configured)
    # As with the emulator, look beside the main checkout too.
    for root in (REPOSITORY, main_checkout()):
        candidate = root.parent / "retal-original"
        if candidate.is_dir():
            return candidate
    return REPOSITORY.parent / "retal-original"


def original_mount_commands() -> List[str]:
    original = original_path()
    if not original.is_dir():
        return []
    return [mount_command("R", original, read_only=True)]


def require_original_path() -> Path:
    original = original_path()
    if not original.is_dir():
        raise SystemExit(
            f"original installation not found at {original}; set RETAL_ORIGINAL"
        )
    return original


def base_command(executable: str, silent: bool = False) -> List[str]:
    command = [
        executable,
        "-defaultconf",
        "-defaultmapper",
        "-conf",
        str(CONFIG),
        "-fastlaunch",
    ]
    if silent:
        # Unattended runs see no gameport whatever the host has plugged in,
        # so the IRQ smoke's timed-out axes do not depend on it; interactive
        # runs keep DOSBox-X's auto joystick.
        command.extend(
            ["-silent", "-exit", "-set", "joystick joysticktype=none"])
    return command


def append_dos_commands(command: List[str], commands: Sequence[str]) -> None:
    for dos_command in commands:
        command.extend(["-c", dos_command])


def run_interactive(executable: str) -> int:
    require_file(NORMAL_TARGET, "normal executable")
    command = base_command(executable)
    commands = [mount_command("C", REPOSITORY)]
    original_commands = original_mount_commands()
    invocation = "RETALC.EXE R:" if original_commands else "RETALC.EXE"

    commands.extend(original_commands)
    commands.extend(["C:", "CD BUILD", invocation])
    append_dos_commands(command, commands)
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_flight_interactive(executable: str) -> int:
    require_file(NORMAL_TARGET, "unified executable")
    original = require_original_path()
    command = base_command(executable)
    append_dos_commands(
        command,
        [
            mount_command("C", REPOSITORY, read_only=True),
            mount_command("R", original, read_only=True),
            "R:",
            "C:\\BUILD\\RETALC.EXE /Z",
        ],
    )
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_flight_arc_watch(executable: str) -> int:
    require_file(FLIGHT_PROFILE_TARGET, "flight profiling executable")
    original = require_original_path()
    command = base_command(executable)
    append_dos_commands(
        command,
        [
            mount_command("C", REPOSITORY, read_only=True),
            mount_command("R", original, read_only=True),
            "R:",
            "C:\\BUILD\\FLTPROF.EXE /A:600",
        ],
    )
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_debugger(executable: str) -> int:
    require_file(DEBUG_TARGET, "debug executable")
    watcom = Path(os.environ.get("WATCOM", ""))
    require_file(watcom / "binw" / "wd.exe", "Open Watcom DOS debugger")
    require_file(watcom / "binw" / "std.trp", "Open Watcom DOS debugger trap")

    command = base_command(executable)
    command.extend(["-set", "cpu cputype=386", "-set", "dosbox memsize=4"])
    commands = [
        mount_command("C", REPOSITORY),
        mount_command("W", watcom, read_only=True),
    ]
    commands.extend(original_mount_commands())
    commands.extend(
        [
            "C:",
            "CD SRC",
            "SET PATH=W:\\BINW",
            "W:\\BINW\\WD.EXE /NOINVOKE /NOMOUSE C:\\BUILD\\DEBUG\\RETALC.EXE",
        ]
    )
    append_dos_commands(command, commands)
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_machine_debugger(executable: str) -> int:
    require_file(NORMAL_TARGET, "normal executable")
    command = base_command(executable)
    command.append("-break-start")
    commands = [mount_command("C", REPOSITORY)]
    commands.extend(original_mount_commands())
    commands.extend(["C:", "CD BUILD", "RETALC.EXE"])
    append_dos_commands(command, commands)
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_video_interactive(executable: str, ega: bool = False) -> int:
    require_file(VIDEO_TARGET, "video smoke executable")
    command = base_command(executable)
    if ega:
        command.extend(["-set", "dosbox machine=ega"])
    append_dos_commands(
        command,
        [
            mount_command("C", REPOSITORY),
            "C:",
            "CD BUILD\\TESTS",
            "VIDSMOKE.EXE HOLD",
        ],
    )
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_title_interactive(executable: str) -> int:
    require_file(NORMAL_TARGET, "normal executable")
    original = require_original_path()
    command = base_command(executable)
    append_dos_commands(
        command,
        [
            mount_command("C", REPOSITORY),
            mount_command("R", original, read_only=True),
            "C:",
            "CD BUILD",
            "RETALC.EXE /T R:",
        ],
    )
    return subprocess.run(command, check=False, env=os.environ.copy()).returncode


def run_menu_smoke_once(
    executable: str, original: Path, video_mode: str, ega: bool
) -> str:
    with tempfile.TemporaryDirectory(prefix="retal-c-menu-") as directory:
        drive = Path(directory)
        mode_argument = " EGA" if ega else ""

        shutil.copy2(MENU_FLOW_TEST_TARGET, drive / MENU_FLOW_TEST_TARGET.name)
        (drive / "MENU.BAT").write_text(
            f"MENUTEST.EXE R:{mode_argument} > MENU.OUT\r\n"
            "IF ERRORLEVEL 1 ECHO 1 >>MENU.STS\r\n"
            "IF NOT ERRORLEVEL 1 ECHO 0 >>MENU.STS\r\n",
            encoding="ascii",
        )
        command = base_command(executable, silent=True)
        command.extend(["-set", "cpu cycles=fixed 30000"])
        if ega:
            command.extend(["-set", "dosbox machine=ega"])
        append_dos_commands(
            command,
            [
                mount_command("C", drive),
                mount_command("R", original, read_only=True),
                "C:",
                "CALL MENU.BAT",
                "EXIT",
            ],
        )
        result = run_silent_emulator(command)
        if result.returncode != 0:
            raise SystemExit(
                f"DOSBox-X failed with host status {result.returncode}:\n"
                f"{result.stdout}{result.stderr}"
            )
        output_path = drive / "MENU.OUT"
        status_path = drive / "MENU.STS"
        if not output_path.is_file() or not status_path.is_file():
            raise SystemExit("DOS menu smoke missed result files")
        output = output_path.read_text(
            encoding="cp437", errors="replace"
        ).replace("\r\n", "\n")
        status = status_path.read_text(encoding="ascii").strip()
        if MENU_FLOW_MARKER not in output or status != "0":
            raise SystemExit(
                f"DOS {video_mode} menu smoke failed ({status!r}), expected "
                f"{MENU_FLOW_MARKER!r}: {output!r}"
            )
        return output.strip()


def run_menu_smoke(executable: str) -> int:
    original = require_original_path()

    require_file(MENU_FLOW_TEST_TARGET, "menu flow executable")
    require_file(original / "RETAL.00", "original RETAL.00")
    require_file(original / "RETAL.01", "original RETAL.01")
    print("VGA: " + run_menu_smoke_once(executable, original, "VGA", False))
    print("EGA: " + run_menu_smoke_once(executable, original, "EGA", True))
    return 0


def run_title_smoke_once(
    executable: str, original: Path, video_mode: str, ega: bool
) -> str:
    with tempfile.TemporaryDirectory(prefix="retal-c-title-") as directory:
        drive = Path(directory)
        mode_argument = " EGA" if ega else ""

        shutil.copy2(TITLE_FLOW_TEST_TARGET, drive / TITLE_FLOW_TEST_TARGET.name)
        (drive / "TITLE.BAT").write_text(
            f"{TITLE_FLOW_TEST_TARGET.name} R:{mode_argument} > TITLE.OUT\r\n"
            "IF ERRORLEVEL 1 ECHO 1 >>TITLE.STS\r\n"
            "IF NOT ERRORLEVEL 1 ECHO 0 >>TITLE.STS\r\n",
            encoding="ascii",
        )
        command = base_command(executable, silent=True)
        command.extend(["-set", "cpu cycles=fixed 30000"])
        if ega:
            command.extend(["-set", "dosbox machine=ega"])
        append_dos_commands(
            command,
            [
                mount_command("C", drive),
                mount_command("R", original, read_only=True),
                "C:",
                "CALL TITLE.BAT",
                "EXIT",
            ],
        )
        result = run_silent_emulator(command)
        if result.returncode != 0:
            raise SystemExit(
                f"DOSBox-X failed with host status {result.returncode}:\n"
                f"{result.stdout}{result.stderr}"
            )
        output_path = drive / "TITLE.OUT"
        status_path = drive / "TITLE.STS"
        if not output_path.is_file() or not status_path.is_file():
            raise SystemExit("DOS title smoke missed result files")
        output = output_path.read_text(
            encoding="cp437", errors="replace"
        ).replace("\r\n", "\n")
        status = status_path.read_text(encoding="ascii").strip()
        if TITLE_FLOW_MARKER not in output or status != "0":
            raise SystemExit(
                f"DOS {video_mode} title smoke failed ({status!r}), expected "
                f"{TITLE_FLOW_MARKER!r}: {output!r}"
            )
        return output.strip()


def run_title_smoke(executable: str) -> int:
    original = require_original_path()

    require_file(TITLE_FLOW_TEST_TARGET, "title flow executable")
    require_file(original / "RETAL.00", "original RETAL.00")
    require_file(original / "RETAL.01", "original RETAL.01")
    print("VGA: " + run_title_smoke_once(executable, original, "VGA", False))
    print("EGA: " + run_title_smoke_once(executable, original, "EGA", True))
    return 0


def run_batch(
    executable: str, specs: Sequence[TestSpec], ega: bool = False
) -> Dict[str, str]:
    for key, target, _ in specs:
        require_file(target, f"{key} executable")

    with tempfile.TemporaryDirectory(prefix="retal-c-smoke-") as directory:
        drive = Path(directory)
        commands: List[str] = []
        for key, target, _ in specs:
            shutil.copy2(target, drive / target.name)
            invocation = target.name

            if key == "MAIN":
                invocation += " /M"
            # DOSBox-X opens the file of both ECHO lines, whichever of them
            # runs, so a second ">" would empty it. The blank keeps "1>" from
            # being read as handle 1. The other tests here do the same.
            commands.extend(
                [
                    f"{invocation} > {key}.OUT",
                    f"IF ERRORLEVEL 1 ECHO 1 >>{key}.STS",
                    f"IF NOT ERRORLEVEL 1 ECHO 0 >>{key}.STS",
                ]
            )
        (drive / "SMOKE.BAT").write_text(
            "\r\n".join(commands) + "\r\n", encoding="ascii"
        )

        command = base_command(executable, silent=True)
        command.extend(["-set", "cpu cycles=max"])
        if ega:
            command.extend(["-set", "dosbox machine=ega"])
        append_dos_commands(
            command,
            [mount_command("C", drive), "C:", "CALL SMOKE.BAT", "EXIT"],
        )
        result = run_silent_emulator(command)
        if result.returncode != 0:
            raise SystemExit(
                f"DOSBox-X failed with host status {result.returncode}:\n"
                f"{result.stdout}{result.stderr}"
            )

        outputs: Dict[str, str] = {}
        for key, _, marker in specs:
            output_path = drive / f"{key}.OUT"
            status_path = drive / f"{key}.STS"
            if not output_path.is_file() or not status_path.is_file():
                raise SystemExit(f"DOS smoke missed result files for {key}")
            output = output_path.read_text(
                encoding="cp437", errors="replace"
            ).replace("\r\n", "\n")
            status = status_path.read_text(encoding="ascii").strip()
            if marker not in output or status != "0":
                raise SystemExit(
                    f"DOS {key} failed ({status!r}), expected {marker!r}: "
                    f"{output!r}"
                )
            outputs[key] = output.strip()
        return outputs


def run_smoke(executable: str) -> int:
    specs: Sequence[TestSpec] = (
        ("MAIN", NORMAL_TARGET, PLATFORM_MARKER),
        *SMOKE_TESTS,
    )
    outputs = run_batch(executable, specs)
    markers = [marker for _, _, marker in specs]
    print(
        "DOSBox-X smoke: "
        + "; ".join(repr(marker) for marker in markers)
        + "; DOS ERRORLEVEL 0"
    )
    print(outputs["VID"])
    print(outputs["IRQ"])
    return 0


def run_flight_smoke(executable: str) -> int:
    require_file(NORMAL_TARGET, "unified executable")
    original = require_original_path()
    with tempfile.TemporaryDirectory(prefix="retal-c-flight-smoke-") as directory:
        drive = Path(directory)
        shutil.copy2(NORMAL_TARGET, drive / NORMAL_TARGET.name)
        (drive / "FLTSMOKE.BAT").write_text(
            "\r\n".join(
                (
                    "@ECHO OFF",
                    "R:",
                    "C:\\RETALC.EXE /C > C:\\FLIGHT.OUT",
                    "IF ERRORLEVEL 1 ECHO 1 >>C:\\FLIGHT.STS",
                    "IF NOT ERRORLEVEL 1 ECHO 0 >>C:\\FLIGHT.STS",
                )
            )
            + "\r\n",
            encoding="ascii",
        )

        command = base_command(executable, silent=True)
        append_dos_commands(
            command,
            [
                mount_command("C", drive),
                mount_command("R", original, read_only=True),
                "C:",
                "CALL FLTSMOKE.BAT",
                "EXIT",
            ],
        )
        result = run_silent_emulator(command)
        if result.returncode != 0:
            raise SystemExit(
                f"DOSBox-X failed with host status {result.returncode}:\n"
                f"{result.stdout}{result.stderr}"
            )
        output_path = drive / "FLIGHT.OUT"
        status_path = drive / "FLIGHT.STS"
        if not output_path.is_file() or not status_path.is_file():
            raise SystemExit("DOS flight smoke missed result files")
        output = output_path.read_text(
            encoding="cp437", errors="replace"
        ).replace("\r\n", "\n")
        status = status_path.read_text(encoding="ascii").strip()
        if status != "0":
            raise SystemExit(
                f"DOS flight failed ({status!r}): {output!r}"
            )
        print("DOS flight smoke: one combat frame; DOS ERRORLEVEL 0")
        return 0


def run_video_smoke_ega(executable: str) -> int:
    specs = (("VID", VIDEO_TARGET, "retal-c video smoke passed"),)
    outputs = run_batch(executable, specs, ega=True)
    print(outputs["VID"])
    return 0


def run_irq_smoke(executable: str) -> int:
    specs = (("IRQ", IRQ_TARGET, "retal-c IRQ smoke passed"),)
    outputs = run_batch(executable, specs)
    print(outputs["IRQ"])
    return 0


def parse_args(arguments: Optional[List[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "mode",
        choices=(
            "run",
            "debug",
            "machine-debug",
            "smoke",
            "video-run",
            "video-run-ega",
            "video-smoke-ega",
            "irq-smoke",
            "title-run",
            "title-smoke",
            "menu-smoke",
            "flight-run",
            "flight-arc-run",
            "flight-smoke",
        ),
    )
    return parser.parse_args(arguments)


def main() -> int:
    args = parse_args()
    executable = resolve_dosbox_x()
    if args.mode == "run":
        return run_interactive(executable)
    if args.mode == "debug":
        return run_debugger(executable)
    if args.mode == "machine-debug":
        return run_machine_debugger(executable)
    if args.mode == "video-run":
        return run_video_interactive(executable)
    if args.mode == "video-run-ega":
        return run_video_interactive(executable, ega=True)
    if args.mode == "video-smoke-ega":
        return run_video_smoke_ega(executable)
    if args.mode == "irq-smoke":
        return run_irq_smoke(executable)
    if args.mode == "title-run":
        return run_title_interactive(executable)
    if args.mode == "title-smoke":
        return run_title_smoke(executable)
    if args.mode == "menu-smoke":
        return run_menu_smoke(executable)
    if args.mode == "flight-run":
        return run_flight_interactive(executable)
    if args.mode == "flight-arc-run":
        return run_flight_arc_watch(executable)
    if args.mode == "flight-smoke":
        return run_flight_smoke(executable)
    return run_smoke(executable)


if __name__ == "__main__":
    raise SystemExit(main())
