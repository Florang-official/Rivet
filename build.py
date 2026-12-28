import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent
COMPILER = ROOT / "build" / "rivet"
OUTPUT_DIR = ROOT / "rivet-out"

parser = argparse.ArgumentParser(description="Build a Rivet source file.")
parser.add_argument("source", help="Path to a .rv source file")
parser.add_argument(
    "--target",
    choices=("linux", "windows", "bootloader"),
    default="linux",
    help="Build target (default: linux)",
)
args = parser.parse_args()

source = Path(args.source).resolve()
if not source.is_file():
    parser.error(f"Source file not found: {source}")

if not COMPILER.is_file():
    parser.error(f"Rivet compiler not found: {COMPILER}")

OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

extensions = {"windows": ".exe", "bootloader": ".img"}
output = OUTPUT_DIR / f"{source.stem}-{args.target}{extensions.get(args.target, '')}"

command = [
    str(COMPILER),
    "--target",
    args.target,
    str(source),
    str(output),
]

print(f"Building {source.name} for {args.target}...")
subprocess.run(command, cwd=ROOT, check=True)
print(f"Build complete: {output}")
