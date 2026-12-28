import pathlib
import subprocess
import sys
import tempfile

compiler = pathlib.Path(sys.argv[1]).resolve()
source = pathlib.Path(sys.argv[2]).resolve()

with tempfile.TemporaryDirectory(prefix="rivet-test-") as temp:
    work = pathlib.Path(temp)

    # Linux: sestavení i spuštění a kontrola očekávaného výstupu.
    linux_name = work / "hello-linux"
    subprocess.run(
        [str(compiler), str(source), str(linux_name)],
        check=True,
        cwd=work,
    )
    result = subprocess.run(
        [str(linux_name)],
        check=True,
        capture_output=True,
        text=True,
    )
    if result.stdout.strip() != "52":
        raise SystemExit(
            f"Linux test: očekáván výstup '52', dostali jsme {result.stdout!r}"
        )

    # Windows: sestavení a kontrola PE32+ x86-64 hlavičky.
    windows_name = work / "hello-windows.exe"
    subprocess.run(
        [
            str(compiler),
            "--target", "windows",
            str(source),
            str(windows_name),
        ],
        check=True,
        cwd=work,
    )

    data = windows_name.read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("Windows test: soubor nemá platnou signaturu MZ")

    pe_offset = int.from_bytes(data[0x3C:0x40], "little")
    if data[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise SystemExit("Windows test: soubor nemá platnou PE signaturu")

    machine = int.from_bytes(data[pe_offset + 4:pe_offset + 6], "little")
    if machine != 0x8664:
        raise SystemExit(
            f"Windows test: očekáván x86-64 PE (0x8664), "
            f"nalezen 0x{machine:04x}"
        )

print("Linux x86-64: OK (program vypsal 52)")
print("Windows x86-64: OK (platný PE32+ soubor)")
