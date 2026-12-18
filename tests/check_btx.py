"""Compile and exercise the Android BTX parser on a host with C++11."""
import argparse
import pathlib
import struct
import subprocess
import tempfile
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument("textures", nargs="?", type=pathlib.Path)
parser.add_argument("--cxx", default="g++")
args = parser.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    test = pathlib.Path(tmp) / "check_btx.exe"
    subprocess.run([args.cxx, "-std=c++11", "-Wall", "-Wextra", "-O2",
                    str(pathlib.Path(__file__).with_name("br_btx.cpp")), "-o", test], check=True)
    if args.textures is None:
        subprocess.run([test], check=True)
    else:
        names = []
        with tempfile.TemporaryFile() as log:
            with subprocess.Popen([test, "--scan"], stdin=subprocess.PIPE, stdout=log) as proc:
                with proc.stdin:
                    for path in sorted(args.textures.glob("*.bpc")):
                        with zipfile.ZipFile(path) as archive:
                            for entry in archive.infolist():
                                if entry.filename.lower().endswith(".btx"):
                                    names.append(f"{path.name}/{entry.filename} ({entry.file_size})")
                                    proc.stdin.write(struct.pack("<I", entry.file_size))
                                    proc.stdin.write(archive.read(entry))
            if proc.returncode or not names:
                raise SystemExit("Incomplete BTX scan")
            log.seek(0)
            for raw in log:
                line = raw.decode().strip()
                if line.startswith("rejected "):
                    print(line, names[int(line.split()[1])])
                else:
                    print(line)
