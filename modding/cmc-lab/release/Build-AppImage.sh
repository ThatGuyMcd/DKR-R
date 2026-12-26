#!/usr/bin/env bash
# Linux x86-64 release from a prepared LLVM 18 / Python 3.12 host.
# Inputs: clean staging directory, type-2 runtime, pinned RecompModTool, licence, output file.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
app="$(realpath -m "$1")"
runtime="$(realpath "$2")"
modtool="$(realpath "$3")"
licence="$(realpath "$4")"
out="$(realpath -m "$5")"
[[ ! -e "$app" && ! -e "$out" ]] || {
  echo "Choose unused staging and output paths" >&2
  exit 2
}
mkdir -p "$app"/{lab/tools/{python/{bin,lib},llvm/{bin,lib},recomp},licenses}
cd "$root"
tar --exclude='__pycache__' --exclude='*.pyc' -cf - engine registry templates sdk examples fallback cmclab.py local_editor.py README.md | tar -C "$app/lab" -xf -
install -m755 "$modtool" "$app/lab/tools/recomp/RecompModTool"
install -m644 "$licence" "$app/licenses/N64Recomp.txt"
install -m755 /usr/bin/python3.12 "$app/lab/tools/python/bin/"
tar -C /usr/lib --exclude='__pycache__' --exclude='*.pyc' --exclude=sitecustomize.py -cf - python3.12 | tar -C "$app/lab/tools/python/lib" -xf -
for name in clang ld.lld llvm-nm llvm-symbolizer; do
  install -m755 "/usr/lib/llvm-18/bin/$name" "$app/lab/tools/llvm/bin/$name"
done
for name in libLLVM.so.18.1 libclang-cpp.so.18.1; do
  install -m644 "/usr/lib/llvm-18/lib/$name" "$app/lab/tools/llvm/lib/$name"
done
for name in python3.12 llvm-18 clang-18 libclang-cpp18 libllvm18 lld-18; do
  install -m644 "/usr/share/doc/$name/copyright" "$app/licenses/$name.txt"
done
cd "$app"
python3 - <<'PY'
from pathlib import Path
import json,hashlib
root=Path("lab")
tools={"clang":"tools/llvm/bin/clang","lld":"tools/llvm/bin/ld.lld","modtool":"tools/recomp/RecompModTool"}
def digest(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()
entries={k:{"path":v,"sha256":digest(root/v)} for k,v in tools.items()}
support={p.relative_to(root).as_posix():digest(p) for p in (root/"tools").rglob("*") if p.is_file() and p.relative_to(root).as_posix() not in tools.values()}
(root/"tools/toolchain.json").write_text(json.dumps(dict(schema=1,tools=entries,support=support)))
PY
cat >AppRun <<'RUN'
#!/bin/sh
set -eu
root="$(dirname "$(readlink -f "$0")")/lab"
export PYTHONHOME="$root/tools/python"
export PYTHONNOUSERSITE=1
unset PYTHONPATH
case "${1:-}" in
--cli) shift; exec "$PYTHONHOME/bin/python3.12" -B "$root/cmclab.py" "$@" ;;
*) exec "$PYTHONHOME/bin/python3.12" -B "$root/local_editor.py" "$@" ;;
esac
RUN
chmod +x AppRun
printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=CMC Lab' 'Icon=cmc-lab' 'Exec=AppRun' 'Terminal=true' 'Categories=Development;' >cmc-lab.desktop
printf '%s\n' '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128"><rect width="128" height="128" rx="25" fill="#0b1f2e"/><path d="M88 33a39 39 0 1 0 0 62" fill="none" stroke="#67d6b5" stroke-width="16"/><circle cx="90" cy="64" r="13" fill="#ffbe52"/></svg>' >cmc-lab.svg
./AppRun --cli doctor | python3 -c 'import sys,json; d=json.load(sys.stdin); assert d["ready"],d["errors"]'
mksquashfs . "$out.squash" -comp gzip -all-root -noappend -no-progress -processors 4
cat "$runtime" "$out.squash" >"$out"
chmod +x "$out"
"$out" --appimage-extract-and-run --cli doctor | python3 -c 'import sys,json; d=json.load(sys.stdin); assert d["ready"],d["errors"]; print("AppImage verified")'
