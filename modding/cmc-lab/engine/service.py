"""Real SDK delegation, tool pinning and immutable build receipts."""
import hashlib,json,os,shutil,subprocess,sys,time,tomllib,zipfile,uuid
from pathlib import Path
from .compiler import SDK,generate,validate
from .model import dump,read_json,save
ROOT=Path(__file__).resolve().parents[1]
BUNDLE=ROOT/"tools"/"toolchain.json"
CONFIG=Path(os.environ.get("CMC_LAB_CONFIG") or (Path.home()/".cmclab"/"toolchain.json"))
def sha(path):
    h=hashlib.sha256()
    with Path(path).open("rb") as f:
        for b in iter(lambda:f.read(1<<20),b""):h.update(b)
    return h.hexdigest()
def sdk_integrity():
    expected=read_json(ROOT/"registry"/"sdk-files.json")
    for rel,digest in expected.items():
        f=SDK/rel
        if not f.is_file() or sha(f)!=digest:raise ValueError("SDK integrity failure: "+rel)
    return len(expected)
def executable(v):
    path=shutil.which(str(v)) or (str(Path(v).resolve()) if Path(v).is_file() else "")
    if not path:raise ValueError("Tool not found: "+str(v))
    return str(Path(path).resolve())
def pin(clang,lld,modtool):
    if BUNDLE.parent.exists():raise ValueError("Portable releases use their included toolchain. Repair by re-extracting the release.")
    sdk_integrity()
    result={}
    for key,v in [("clang",clang),("lld",lld),("modtool",modtool)]:
        path=executable(v);result[key]={"path":path,"sha256":sha(path)}
    # Pinning is explicit; this does not establish upstream provenance/compatibility.
    save(CONFIG,result)
    return doctor()
def doctor():
    bundled=BUNDLE.parent.exists()
    result={"python":sys.version.split()[0],"pythonSupported":sys.version_info>=(3,11),"sdk":"2.1","sdkFiles":0,"ready":False,"source":"bundled" if bundled else "developer","tools":{},"errors":[],"note":"Bundled tool hashes are checked against the release manifest; runtime tests still require DKR-R." if bundled else "Tool pins must come from a trusted matching DKR-R toolchain; hash checks are not compatibility certification."}
    try:result["sdkFiles"]=sdk_integrity()
    except Exception as e:result["errors"].append(str(e))
    config={}
    def bundled_file(rel,digest):
        raw=Path(rel)
        if raw.is_absolute() or ".." in raw.parts:raise ValueError("Invalid bundled path")
        path=(ROOT/raw).resolve()
        if not path.is_relative_to(BUNDLE.parent.resolve()) or not path.is_file() or sha(path)!=digest:
            raise ValueError("Missing or changed bundled file: "+rel+"; re-extract CMC Lab")
        return path
    try:
        if bundled:
            manifest=read_json(BUNDLE)
            if manifest["schema"]!=1:raise ValueError("Unsupported bundle manifest")
            config=manifest["tools"]
            for rel,digest in manifest["support"].items():bundled_file(rel,digest)
            if Path(sys.executable).resolve()!= (BUNDLE.parent/"python"/"python.exe").resolve():raise ValueError("Start CMC-Lab.exe to use its bundled Python")
        else:config=read_json(CONFIG)
    except Exception as e:
        if bundled:result["errors"].append("Bundle: "+str(e))
    for key,candidate in [("clang","clang"),("lld","ld.lld"),("modtool","RecompModTool")]:
        try:
            r=config.get(key)
            if not r:raise ValueError("Bundled tool missing" if bundled else "Not explicitly pinned; detected candidate: "+str(shutil.which(candidate) or "none"))
            path=bundled_file(r["path"],r["sha256"]) if bundled else Path(r["path"])
            if not bundled and (not path.is_file() or sha(path)!=r["sha256"]):raise ValueError("Missing or changed executable; re-pin trusted file")
            result["tools"][key]={"path":str(path),"sha256":r["sha256"],"verified":True}
        except Exception as e:result["tools"][key]={"verified":False,"error":str(e)};result["errors"].append(key+": "+str(e))
    result["ready"]=result["pythonSupported"] and not result["errors"]
    return result
def stage(p,project_path,dest):
    dest=Path(dest)
    if dest.exists():raise ValueError("Destination must be new")
    files=generate(p);dest.mkdir(parents=True)
    for rel,data in files.items():
        target=dest/rel;target.parent.mkdir(parents=True,exist_ok=True);target.write_text(data,encoding="utf8")
    if p.get("mode")!="source":
        base=Path(project_path).resolve().parent
        for r in p.get("resources",[]):
            src=base/r["path"]
            if src.is_symlink() or src.parent.is_symlink() or not src.is_file() or not src.resolve().is_relative_to(base):raise ValueError("Missing/unsafe resource "+r["path"])
            if src.stat().st_size>32*1024*1024:raise ValueError("Resource exceeds 32 MiB")
            if r.get("sha256") and r["sha256"]!=sha(src):raise ValueError("Resource changed: "+r["path"])
            out=dest/r["path"];out.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(src,out)
        if sum(f.stat().st_size for f in (dest/"assets").glob("*") if f.is_file())>32*1024*1024:raise ValueError("Resource total exceeds 32 MiB")
    return files
def inspect(nrm):
    nrm=Path(nrm).resolve()
    if nrm.suffix.lower() not in (".nrm",".dkrcode") or not nrm.is_file() or nrm.stat().st_size>32*1024*1024:raise ValueError("Choose a bounded NRM package")
    p=subprocess.run([sys.executable,str(SDK/"tools.py"),"inspect",str(nrm)],capture_output=True,text=True,timeout=45)
    if p.returncode:raise ValueError("SDK package inspection failed: "+(p.stdout+p.stderr)[-12000:])
    with zipfile.ZipFile(nrm) as z:
        if len(z.infolist())>512 or sum(x.file_size for x in z.infolist())>64*1024*1024:raise ValueError("Archive outside SDK budget")
        metadata=json.loads(z.read("dkr.json"));manifest=json.loads(z.read("mod.json"))
    return {"path":str(nrm),"sha256":sha(nrm),"bytes":nrm.stat().st_size,"metadata":metadata,"manifest":manifest,"inspection":p.stdout}
def build(p,project_path,output_root,source_map=False):
    runid=time.strftime("%Y%m%d-%H%M%S")+"-"+uuid.uuid4().hex[:8]
    root=Path(output_root).resolve()/runid;root.mkdir(parents=True)
    receipt={"id":runid,"status":"failed","stages":[],"runtime":"pending","path":str(root),"projectHash":hashlib.sha256(dump(p).encode()).hexdigest()}
    def record(stage_,msg):receipt["stages"].append({"stage":stage_,"message":msg})
    try:
        issues=validate(p)
        if any(x["severity"]=="error" for x in issues):raise ValueError("Graph validation failed")
        record("validate","Static validation passed")
        stage(p,project_path,root/"source");record("generate","Source and metadata staged")
        status=doctor()
        if not status["ready"]:raise ValueError("Toolchain unavailable: "+"; ".join(status["errors"]))
        conf=status["tools"]
        args=[sys.executable,str(SDK/"build.py"),str(root/"source"),"--output",str(root/"build"),"--clang",conf["clang"]["path"],"--lld",conf["lld"]["path"],"--mod-tool",conf["modtool"]["path"]]
        if source_map:args.append("--source-map")
        # Toolchain has been explicitly pinned by author; no executable path comes from project.
        with (root/"build.log").open("w",encoding="utf8") as log:
            env=os.environ.copy()
            if status["source"]=="bundled":env["PATH"]=str(Path(conf["clang"]["path"]).parent)+os.pathsep+env.get("PATH","")
            proc=subprocess.run(args,stdout=log,stderr=subprocess.STDOUT,timeout=600,check=False,env=env)
        if proc.returncode:raise ValueError("SDK builder exited with code "+str(proc.returncode)+"; see build.log")
        record("compile/link/package","SDK build.py returned success")
        manifest=tomllib.loads((root/"source"/"mod.toml").read_text(encoding="utf8"))["manifest"]
        info=inspect(root/"build"/(manifest["id"]+".nrm"))
        record("inspect","SDK inspection passed")
        receipt.update(status="inspected",package=info,toolchain=conf)
    except Exception as e:record("failed",str(e));receipt["error"]=str(e)
    receipt["log"]=(root/"build.log").read_text(encoding="utf8",errors="replace")[-40000:] if (root/"build.log").exists() else ""
    save(root/"receipt.json",receipt);return receipt
def export_source(p,project_path,out):
    out=Path(out)
    if out.exists():raise ValueError("Choose a new export ZIP")
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        stage(p,project_path,Path(tmp)/"source")
        with zipfile.ZipFile(out,"x",zipfile.ZIP_DEFLATED) as z:
            for f in sorted((Path(tmp)/"source").rglob("*")):
                if f.is_file():z.write(f,f.relative_to(Path(tmp)/"source").as_posix())
    return {"path":str(out),"sha256":sha(out)}
def export_package(receipt_file,out):
    r=read_json(receipt_file)
    if r.get("status")!="inspected":raise ValueError("Only a real inspected build may be exported")
    info=r["package"];src=Path(info["path"])
    if not src.is_file() or sha(src)!=info["sha256"]:raise ValueError("Package has changed")
    inspect(src)
    with Path(out).open("xb") as dest,src.open("rb") as f:shutil.copyfileobj(f,dest)
    return {"path":str(out),"sha256":sha(out)}
