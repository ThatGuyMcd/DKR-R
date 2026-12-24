"""Exercise loopback UI HTTP contract (not a rendered browser interaction test)."""
import unittest,subprocess,sys,re,urllib.request,json,base64,io,zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class LocalTest(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
    cls.proc=subprocess.Popen([sys.executable,str(ROOT/"local_editor.py"),"--port","0","--no-browser"],cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    line=cls.proc.stdout.readline();cls.base=re.search(r"http://127\.0\.0\.1:\d+",line).group()
    cls.html=urllib.request.urlopen(cls.base).read().decode();cls.token=re.search(r'name="cmc-token" content="([^"]+)"',cls.html).group(1)
 @classmethod
 def tearDownClass(cls):
    cls.proc.terminate();cls.proc.wait(timeout=10)
 def api(self,cmd,payload={}):
    req=urllib.request.Request(self.base+"/api/"+cmd,data=json.dumps(payload).encode(),headers={"Content-Type":"application/json","X-CMC-Token":self.token,"Origin":self.base})
    return json.load(urllib.request.urlopen(req))
 def test_all(self):
    self.assertIn("CMC LAB",self.html)
    self.assertIn("drawWires",urllib.request.urlopen(self.base+"/app.js").read().decode())
    self.assertIn(".graph",urllib.request.urlopen(self.base+"/style.css").read().decode())
    cat=self.api("catalog");self.assertEqual(len(cat["nodes"]),70)
    p=self.api("new",{"template":"starting-bananas"});self.assertFalse(any(i["severity"]=="error" for i in self.api("validate",{"project":p})["issues"]))
    f=self.api("preview",{"project":p})["files"];self.assertIn("dkr_racer_set",f["main.c"])
    exp=self.api("export-source",{"project":p});z=zipfile.ZipFile(io.BytesIO(base64.b64decode(exp["data"])));self.assertIn("mod.toml",z.namelist())
    d=self.api("doctor");self.assertIn("ready",d)
 def test_unauthorized(self):
    req=urllib.request.Request(self.base+"/api/catalog",data=b"{}",headers={"Content-Type":"application/json"})
    with self.assertRaises(urllib.error.HTTPError) as ctx:urllib.request.urlopen(req)
    self.assertEqual(ctx.exception.code,403)
if __name__=="__main__":unittest.main(verbosity=2)
