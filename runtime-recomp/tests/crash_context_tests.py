"""Exercise the real fatal signal writer in an isolated process."""

from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile

if len(sys.argv) != 2:
    # The dependency-free tooling suite cannot build the native probe. CTest
    # supplies its compiled path on both Windows and Linux.
    print("Native crash-context probe is exercised by CTest (DKRCrashContext).")
    sys.exit(0)

result = subprocess.run([sys.argv[1], "--fault"], capture_output=True, text=True, check=False, timeout=15)
if sys.platform == "win32":
    assert result.returncode == 0, result
    assert re.search(r"\[boot\]\[binary\] id=[a-fA-F0-9]{16,64} format=PE", result.stderr)
    frames = re.findall(r"frame=[12] pc=0x([A-F0-9]+) module=\S+ base=0x([A-F0-9]+) rva=0x([A-F0-9]+)", result.stderr)
    assert len(frames) == 2 and frames[0][1] != frames[1][1], result.stderr
    assert all(int(pc, 16) - int(base, 16) == int(rva, 16) for pc, base, rva in frames)
    print("EXE and external-DLL addresses use their own module base.")
    sys.exit(0)
assert result.returncode == 139, result
assert re.search(r"\[boot\]\[binary\] id=[a-f0-9]{8,64} format=ELF", result.stderr)
assert "[boot][crash] signal=11" in result.stderr
assert re.search(r"frame=0 pc=0x[0-9a-f]+ module-id=[a-f0-9]{8,64} base=0x[0-9a-f]+ rva=0x[0-9a-f]+", result.stderr)
assert re.search(r"frame=1 pc=0x[0-9a-f]+ module-id=[a-f0-9]{8,64}", result.stderr)
assert "sp=0x" in result.stderr
print("Native fault PC/module/build identity survived an actual SIGSEGV.")

if sys.platform == "linux" and platform.machine() in ("x86_64", "aarch64"):
    with tempfile.TemporaryDirectory(prefix="private-path-") as directory:
        library = Path(directory) / "libfixture.so.2"
        library.write_bytes(bytes(4096))
        for mode in ("anonymous", "bad-stack"):
            result = subprocess.run([sys.argv[1], mode, str(library)], capture_output=True, text=True, timeout=15)
            assert result.returncode == 139, result
            log = result.stderr
            assert "signal=11 code=1 memory-address=0x0" in log and "thread-name=renderer??" in log, log
            assert "mapping=file library=libfixture.so.2 perms=r--p mapping-offset=0x8 file-offset=0x8" in log, log
            assert "module-id=unknown mapping=anonymous perms=r-xp mapping-offset=0x10" in log, log
            assert "private-path-" not in log and "0x12345678" not in log, log
            if mode == "anonymous":
                frame = re.search(r"frame=1 .*module-id=([a-f0-9]+) base=0x[0-9a-f]+ rva=(0x[0-9a-f]+)", log)
                assert frame, log
                candidates = [line for line in log.splitlines() if "stack-candidate=" in line]
                assert candidates == [
                    f"[boot][crash] stack-candidate=1 sp-offset=0x10 module-id={frame[1]} rva={frame[2]}"
                ], log
            else:
                assert "stack-candidate=" not in log, log
    print("Late file and anonymous mappings classified. Only executable stack candidates were recorded.")
