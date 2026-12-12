#!/usr/bin/python3
"""Deploy the public tools into a private Wine prefix or CrossOver bottle."""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parent
SUPPORT = Path.home() / "Library/Application Support"
ROOT = SUPPORT / "Mac Wine Tools"
CACHE = Path.home() / "Library/Caches/Mac Spice Tools"
CX = Path("/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin")
ENGINE = ROOT / "engine/Wine Devel.app"
WINE = ENGINE / "Contents/Resources/wine/bin/wine"
MARKER = ".mac-spice-tools"
PINNED = {
    "loader": (
        "https://github.com/spice2x/spice2x.github.io/releases/download/26-11-20/"
        "spice2x-26-11-20-full.zip",
        "beafc0fadf18d7294315f24dc47fdc408e637f66c84d59a3d11098da7b3e63f5"),
    "graphics": (
        "https://github.com/alexhohn/DXVK-macOS/releases/download/v1.10.3-metal-d3d9-1/"
        "dxvk-macOS-async-v1.10.3-metal-d3d9-1.tar.gz",
        "83ef5fd0357bcb5a5ca0dd8eced5d3707057be0f99b43f87c4ca0984d71a4036"),
    "directx": (
        "https://download.microsoft.com/download/8/4/a/84a35bf1-dafe-4ae8-82af-ad2ae20b6b14/"
        "directx_Jun2010_redist.exe",
        "053f76dcbb28802e23341b6a787e3b0791c0fa5c8d4d011b1044172dbf89c73b"),
    "compiler": (
        "https://files.pythonhosted.org/packages/16/a8/"
        "6989b2d0f61f6b33ec7f711b48089fc9d1a53787ce657e81b0b941d22f59/"
        "ziglang-0.14.1-py3-none-macosx_12_0_arm64.whl",
        "eae7d46746b8e80a4d1a8369b09f7a6aace973ee39207b1b63cfb6bb086e84dc"),
    "wine": (
        "https://github.com/Gcenx/macOS_Wine_builds/releases/download/11.23/"
        "wine-devel-11.23-macos-x64.tar.xz",
        "65b8b5c9a3efce2c9048e3f1210d2e16800266fd641b4ed608a74332fad23a40"),
    "decoder": (
        "https://gstreamer.freedesktop.org/data/pkg/osx/1.24.13/"
        "gstreamer-1.0-1.24.13-universal.pkg",
        "a18458c7cd61e5f2c71bb17c6eb88d54493adb964ec30dd53d96244aac537839"),
}


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def run(*args, **options):
    subprocess.run(args, check=True, **options)


def verify(path, expected):
    digest = hashlib.sha256()
    with path.open("rb") as src:
        for chunk in iter(lambda: src.read(1024 * 1024), b""):
            digest.update(chunk)
    require(digest.hexdigest() == expected, f"SHA-256 mismatch for {path}. Check the download before retrying.")


def fetch(key):
    url, digest = PINNED[key]
    CACHE.mkdir(parents=True, exist_ok=True)
    path = CACHE / url.split("/")[-1]
    if path.exists():
        verify(path, digest)
        return path
    print(f"Downloading and checking {path.name}", flush=True)
    with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
        part = Path(tmp) / path.name
        run("/usr/bin/curl", "-q", "--fail", "--location", "--proto", "=https",
            "--proto-redir", "=https", "--connect-timeout", "30", "--retry", "3",
            "--progress-bar", "--output", part, url)
        verify(part, digest)
        part.replace(path)
    return path


def unpack(archive, target, *members):
    run("/usr/bin/tar", "-xf", archive, "-C", target, *members)


def detect(source, modules):
    # Derive the profile from the pinned loader's option and module declarations.
    options = (source / "launcher/options.cpp").read_text()
    launcher = (source / "launcher/launcher.cpp").read_text()
    prefixes = re.findall(r'\.name\s*=\s*"(\w+)sounddevice"', options)
    sizes = re.findall(r'\.name\s*=\s*"sp2x-(\w+)subsize",[^}]*?\.game_name\s*=\s*"([^"]+)"', options)
    found = []
    for flags in prefixes:
        pattern = r'check_dll\("([\w.-]+\.dll)"\)[^}]*?attach_' + flags + r'\s*=\s*true'
        for module in re.findall(pattern, launcher):
            if not (modules / module).is_file():
                continue
            for name, profile in sizes:
                if name.startswith(flags) and name != flags:
                    found.append(dict(MWT_MODULE=module, MWT_PROFILE=profile,
                                      MWT_FLAGS=flags, MWT_CABINET=name[len(flags):]))
    require(len(found) == 1, "Could not identify a single supported module. Check contents/modules or use the manual guide.")
    return found[0]


def decoder(work, game):
    pkg = work / "pkg"
    run("/usr/sbin/pkgutil", "--expand", fetch("decoder"), pkg)
    unpack(pkg / "gstreamer-1.0-libav-1.24.13-universal.pkg/Payload", work, "./lib/*")
    out = game / "codec"
    (out / "plugins").mkdir(parents=True)
    libs = ["libavcodec.60", "libavfilter.9", "libavformat.60", "libavutil.58", "libswresample.4"]
    for lib in libs + ["libgstlibav"]:
        plugin = lib == "libgstlibav"
        src = work / "lib" / ("gstreamer-1.0" if plugin else "") / (lib + ".dylib")
        dst = out / ("plugins" if plugin else "") / src.name
        run("lipo", src, "-thin", "x86_64", "-output", dst)
        base = "@loader_path/.." if plugin else "@loader_path"
        changes = []
        for dep in libs:
            changes.extend(["-change", f"@rpath/{dep}.dylib", f"{base}/{dep}.dylib"])
        run("install_name_tool", *changes, "-change", "@rpath/libz.1.dylib", "/usr/lib/libz.1.dylib",
            "-change", "@rpath/libbz2.1.dylib", "/usr/lib/libbz2.1.0.dylib", dst)
        run("codesign", "-f", "-s", "-", dst)


def prepare(work, content, cross):
    loader = fetch("loader")
    unpack(loader, work, "src/spice2x-main.tar.gz")
    source = work / "spice2x"
    unpack(work / "src/spice2x-main.tar.gz", work, "spice2x/launcher/options.cpp",
           "spice2x/launcher/launcher.cpp", "spice2x/external/asio")
    settings = detect(source, content / "modules")
    settings["MWT_CONTENTS"] = str(content)
    check_settings(settings)
    stage = work / "MWT"
    stage.mkdir()
    unpack(loader, stage, "spice64.exe", "spicecfg.exe", "stubs")
    for directory in ("dev", "modules", "prop", "patches"):
        src = content / directory
        if directory == "patches" and not src.exists():
            (stage / directory).mkdir()
        else:
            shutil.copytree(src, stage / directory, symlinks=True)
    (stage / "data").symlink_to(content / "data", target_is_directory=True)
    shutil.copyfile(REPO / "mwt-vsync.conf", stage / "mwt-vsync.conf")
    graphics = fetch("graphics")
    dll = "dxvk-macOS-async-v1.10.3-metal-d3d9-1/x64/d3d9.dll"
    unpack(graphics, work, dll)
    (work / dll).rename(stage / "d3d9.dll")
    directx = fetch("directx")
    for name in ("d3dx9_43", "D3DCompiler_43"):
        cab = f"Jun2010_{name}_x64.cab"
        unpack(directx, work, cab)
        unpack(work / cab, stage, name + ".dll")
    if cross:
        decoder(work, stage)
    unpack(fetch("compiler"), work, "ziglang")
    zig = work / "ziglang/zig"
    zig.chmod(0o700)
    print("Building the Core Audio bridge", flush=True)
    run("/bin/bash", REPO / "Audio/build.sh", stage,
        env=dict(os.environ, ZIG=str(zig), ASIO_INCLUDE=str(source / "external/asio"),
                 ZIG_GLOBAL_CACHE_DIR=str(work / "zig-cache"), ZIG_LOCAL_CACHE_DIR=str(work / "zig-local")))
    (stage / MARKER).write_text("1\n")
    return stage, settings


def check_settings(values):
    path = ROOT / "launch.conf"
    if path.exists():
        saved = dict(line.split("=", 1) for line in path.read_text().splitlines()
                     if line and not line.startswith("#"))
        saved.setdefault("MWT_CONTENTS", str((REPO.parent / "contents").resolve()))
        require(all(saved.get(k) == v for k, v in values.items()),
                f"Existing {path} differs. Review it manually. No settings were replaced.")


def runtime(cross, prefix):
    if cross:
        if not prefix.exists():
            run(CX / "cxbottle", "--bottle", "WineTools", "--create", "--template", "win10_64")
        return [CX / "wine", "--bottle", "WineTools", "--wait"], dict(os.environ)
    if not ENGINE.exists():
        ENGINE.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ENGINE.parent) as tmp:
            unpack(fetch("wine"), tmp)
            app = Path(tmp) / ENGINE.name
            require((app / WINE.relative_to(ENGINE)).is_file(), "Wine archive layout changed.")
            app.rename(ENGINE)
    env = dict(os.environ, WINEPREFIX=str(prefix), PATH=f"{WINE.parent}:{os.environ['PATH']}",
               WINEDLLOVERRIDES="winemenubuilder.exe=d")
    if not (prefix / "system.reg").is_file():
        run(WINE, "wineboot", "-u", env=env)
    return [WINE], env


def register(windows):
    clsid = "{94D1AA5F-679E-497D-AB40-C843A12F4567}"
    key = r"HKLM\SOFTWARE\ASIO\MWT Core Audio"
    server = rf"HKLM\SOFTWARE\Classes\CLSID\{clsid}\InprocServer32"
    for name, value in (("Description", "MWT Core Audio"), ("CLSID", clsid)):
        windows("reg.exe", "add", key, "/v", name, "/d", value, "/f", "/reg:64")
    windows("reg.exe", "add", server, "/ve", "/d", r"C:\MWT\MWTAudio.dll", "/f", "/reg:64")
    windows("reg.exe", "query", server, "/ve", "/reg:64")


def install(content, cross, dry_run):
    content = content.resolve()
    require(content.is_dir() and REPO not in (content, *content.parents),
            "Place your private contents folder beside this repository or use --contents PATH.")
    require(not any(c in str(content) for c in "\r\n"), "Choose a path without line breaks.")
    for name in ("dev", "modules", "prop"):
        require((content / name).is_dir(), f"Missing directory {content / name}")
    require((content / "data/graphic/0/title.ifs").is_file(), "Missing data files. Check --contents.")
    if cross:
        require(all(os.access(CX / n, os.X_OK) for n in ("wine", "cxbottle")),
                "Install and activate CrossOver in Applications first, or omit --crossover.")
    elif ENGINE.exists():
        require(os.access(WINE, os.X_OK), f"Check the existing Wine installation in {ENGINE}.")
    prefix = SUPPORT / "CrossOver/Bottles/WineTools" if cross else ROOT / "prefix"
    drive = prefix / "drive_c"
    game = drive / "MWT"
    user = "crossover" if cross else os.environ["USER"]
    xml = drive / "users" / user / "AppData/Roaming/spicetools.xml"
    settings_path = ROOT / "launch.conf"
    existing = os.path.lexists(game)
    if existing:
        require(not game.is_symlink() and (game / MARKER).is_file(),
                f"Existing installation at {game}. Refusing to overwrite it.")
        require((game / "data").is_dir() and (game / "data").samefile(content / "data"),
                "Existing installation points to different data. Check --contents.")
        require(settings_path.is_file(), f"Missing {settings_path}. See README step 7.")
    print(f"{'Check' if existing else 'Install'} {'CrossOver' if cross else 'Wine'} at {game}")
    if dry_run:
        print("Local layout checked. No downloads, builds or changes made.")
        return
    ROOT.mkdir(parents=True, exist_ok=True)
    if not existing:
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            stage, settings = prepare(Path(tmp), content, cross)
            cmd, env = runtime(cross, prefix)
            require(drive.is_dir(), "The runtime did not create its Windows drive.")
            require(not os.path.lexists(game), "Destination appeared during setup. Stopping.")
            if not settings_path.exists():
                with settings_path.open("x") as out:
                    for key, value in settings.items():
                        print(f"{key}={value}", file=out)
            stage.rename(game)
    else:
        cmd, env = runtime(cross, prefix)

    def windows(*args):
        run(*cmd, *args, cwd=game, env=env)

    for name in ("spicecfg.exe", "spice64.exe", "mwt-output", "MWTAudio.dll", "d3d9.dll",
                 "d3dx9_43.dll", "D3DCompiler_43.dll", "mwt-vsync.conf"):
        require((game / name).is_file(), f"Missing {game / name}. See the manual setup guide.")
    if not (game / ".audio-registered").exists():
        register(windows)
        (game / ".audio-registered").touch()
    if not xml.exists():
        print("Map your controls in SpiceCFG, then close it to finish setup.", flush=True)
        windows(r"C:\MWT\spicecfg.exe", "-runas", "user", "-forcesoftware")
    require(xml.is_file(), "No saved SpiceCFG profile found. Run this command again to finish.")
    run("/bin/bash", "-eu", "-c", 'source ./runtime.sh; test -f "$1/modules/$MWT_MODULE"; '
        '/usr/bin/python3 session_profile.py "$2" /dev/null', "check", game, xml,
        env=dict(os.environ, MWT_CONFIG=str(settings_path)), cwd=REPO)
    print("Setup checked. Open spice.command and select mode", 1 if cross else 3, "for offline play.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--contents", type=Path, default=REPO.parent / "contents",
                        help="path to the private contents folder")
    parser.add_argument("--crossover", action="store_true", help="use installed CrossOver instead of Gcenx Wine")
    parser.add_argument("--dry-run", action="store_true", help="check local paths without making changes")
    args = parser.parse_args()
    os.umask(0o077)
    require(sys.platform == "darwin", "Run this installer on an Apple silicon Mac.")
    require(os.geteuid() != 0, "Run setup as your regular account without sudo.")
    require(subprocess.check_output(["/usr/bin/uname", "-m"]).strip() == b"arm64",
            "Use a native Apple silicon Terminal window.")
    if not args.dry_run:
        run("/usr/bin/xcrun", "--find", "clang", stdout=subprocess.DEVNULL)
        require(subprocess.run(["/usr/bin/arch", "-x86_64", "/usr/bin/true"]).returncode == 0,
                "Install Rosetta using Apple's prompt and retry.")
    install(args.contents, args.crossover, args.dry_run)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError, ET.ParseError) as error:
        sys.exit(f"Setup stopped. {error}")
