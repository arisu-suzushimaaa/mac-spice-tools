"""Manage optional PHOENIXWAN+ LMT USB recovery for the current macOS login."""
import argparse
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile

LABEL = "local.phoenixwan.usb-recovery"
DOMAIN = f"gui/{os.getuid()}"
SERVICE = f"{DOMAIN}/{LABEL}"
LAUNCHCTL = "/bin/launchctl"


def loaded():
    return subprocess.run([LAUNCHCTL, "print", SERVICE], stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode == 0


def build(binary):
    source = Path(__file__).resolve().with_name("watch.c")
    subprocess.run(["/usr/bin/xcrun", "clang", "-Wall", "-Wextra", "-O2", source,
                    "-framework", "CoreFoundation", "-framework", "IOKit",
                    "-o", binary], check=True)
    subprocess.run([binary, "--test"], check=True)


def manage(action, home):
    folder = home / "Library/Application Support/Mac Spice Tools/PHOENIXWAN"
    binary = folder / "watch"
    agent = home / "Library/LaunchAgents" / (LABEL + ".plist")
    config = dict(Label=LABEL, ProgramArguments=[str(binary)], WorkingDirectory=str(folder),
                  KeepAlive=True, RunAtLoad=True, ThrottleInterval=20,
                  LimitLoadToSessionType="Aqua", ProcessType="Background")
    if action == "status":
        print("Recovery agent:", "loaded" if loaded() else "not loaded")
        if agent.is_file():
            print("Agent:", agent)
        if folder.is_dir():
            print("Log:", folder / "recovery.log")
        return

    if action in ("test", "observe"):
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / "watch"
            build(probe)
            if action == "observe":
                subprocess.run([probe, "--observe"], check=True)
        return

    if agent.is_symlink() or folder.is_symlink() or binary.is_symlink():
        raise ValueError("Unexpected symbolic link in recovery installation.")
    if agent.exists() and plistlib.loads(agent.read_bytes()) != config:
        raise ValueError(f"Another recovery installation owns {agent}. Leaving it in place.")
    active = loaded()
    if active and not agent.exists():
        raise ValueError("Another recovery agent is already loaded. Leaving it in place.")

    if action == "uninstall":
        if not agent.exists():
            print("No managed installation found.")
            return
        if active:
            subprocess.run([LAUNCHCTL, "bootout", SERVICE], check=True)
        binary.unlink(missing_ok=True)
        agent.unlink()
        print("Removed automatic recovery. Any local logs remain in", folder)
        return

    if agent.exists():
        if not binary.is_file():
            raise ValueError("Missing helper. Run uninstall and then install.")
        if not active:
            subprocess.run([LAUNCHCTL, "bootstrap", DOMAIN, agent], check=True)
        print("Recovery agent already installed.")
        return

    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    agent.parent.mkdir(parents=True, exist_ok=True)
    # Publish only a tested binary. Never replace a pre-existing file.
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        staged = Path(tmp) / "watch"
        build(staged)
        staged.chmod(0o700)
        os.link(staged, binary)
    try:
        with agent.open("xb") as stream:
            plistlib.dump(config, stream)
        subprocess.run([LAUNCHCTL, "bootstrap", DOMAIN, agent], check=True)
    except FileExistsError:
        binary.unlink()
        raise
    except Exception:
        agent.unlink(missing_ok=True)
        binary.unlink(missing_ok=True)
        raise
    print("Automatic recovery enabled. Log:", folder / "recovery.log")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["install", "status", "uninstall", "test", "observe"])
    args = parser.parse_args()
    if sys.platform != "darwin" or os.geteuid() == 0:
        parser.error("Run on macOS as your regular user without sudo.")
    os.umask(0o077)
    manage(args.action, Path.home())


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, plistlib.InvalidFileException, subprocess.CalledProcessError) as exc:
        sys.exit(f"Recovery setup stopped. {exc}")
