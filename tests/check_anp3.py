"""Run the native ANP3 reader checks, optionally scanning mesh/br_anim.bpc."""
import argparse
import pathlib
import struct
import subprocess
import tempfile
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument("archive", nargs="?", type=pathlib.Path)
parser.add_argument("--cxx", default="g++")
args = parser.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    test = pathlib.Path(tmp) / "br_anp3.exe"
    subprocess.run([args.cxx, "-std=c++11", "-Wall", "-Wextra", "-O2",
                    str(pathlib.Path(__file__).with_name("br_anp3.cpp")), "-o", test], check=True)
    if not args.archive:
        subprocess.run([test], check=True)
    else:
        with zipfile.ZipFile(args.archive) as archive, tempfile.TemporaryFile() as stream:
            members = [e for e in archive.infolist() if e.filename.lower().endswith(".ani")]
            for entry in members:
                stream.write(struct.pack("<I", entry.file_size))
                stream.write(archive.read(entry))
            stream.seek(0)
            result = subprocess.run([test, "--scan"], stdin=stream, stdout=subprocess.PIPE,
                                    check=True, text=True)
            print(result.stdout, end="")
            if (f"Parsed {len(members)} blocks," not in result.stdout or
                    "ped: reference counts matched" not in result.stdout):
                raise SystemExit("Incomplete ANP3 scan or missing ped block")
