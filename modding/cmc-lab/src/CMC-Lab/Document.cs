using System;
using System.Linq;
using System.IO;
using System.Text;
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Threading;
using Obj = System.Collections.Generic.Dictionary<string, object>;
using IO = System.IO.Path;

namespace CmcLab {
public partial class LabWindow {
    TextBox edited;
    Action<string> applyEdit;
    string recoveryId, cancelFile, latestAttempt;
    int generation;
    bool smokeMode;
    readonly Dictionary<string,string> inspected = new Dictionary<string,string>();

    void Track(TextBox input,Action<string> apply) {
        input.TextChanged+=(s,e)=>{edited=input;applyEdit=apply;};
        input.PreviewLostKeyboardFocus+=(s,e)=>{
            if(edited!=input)return;
            try{CommitEdit();}catch(Exception ex){SetStatus(ex.Message);input.ToolTip=ex.Message;e.Handled=true;}
        };
    }
    void CommitEdit(){
        if(edited==null)return;
        var box=edited;var commit=applyEdit;
        edited=null;applyEdit=null;
        try{commit(box.Text);}catch{edited=box;applyEdit=commit;throw;}
    }
    void CancelWire(){pendingNode=null;pendingPin=null;}
    void KeyCommand(object sender,KeyEventArgs e){
        if(e.Key==Key.Escape){CancelWire();SetStatus("Connection cancelled");return;}
        if(Keyboard.Modifiers!=ModifierKeys.Control)return;
        if(e.Key==Key.S){Safe(Save);e.Handled=true;return;}
        if(Keyboard.FocusedElement is TextBox)return;
        if(e.Key==Key.Z){Undo();e.Handled=true;}
        if(e.Key==Key.Y){Redo();e.Handled=true;}
    }
    string Recovery {get{return IO.Combine(work,"recovery-"+recoveryId+".json");}}
    static string FileRevision(string path){
        if(String.IsNullOrEmpty(path)||!File.Exists(path))return "";
        using(var hash=System.Security.Cryptography.SHA256.Create())
        using(var f=File.OpenRead(path))return BitConverter.ToString(hash.ComputeHash(f));
    }
    string savedRevision="";
    void Retire(){
        if(recoveryId==null)return;
        try{File.Delete(Recovery);File.Delete(Recovery+".bak");}catch(IOException e){SetStatus(e.Message);}
    }
    void Autosave(){
        CommitEdit();
        if(!dirty)return;
        Atomic(Recovery,Serialize(O("path",currentFile,"base",savedRevision,"project",project,
            "utc",DateTime.UtcNow.ToString("o"))));
    }
    void Recover(){
        foreach(var name in Directory.GetFiles(work,"recovery-*.json").OrderByDescending(File.GetLastWriteTimeUtc)){
            try{
                var entry=Parse(File.ReadAllText(name));var p=D(Get(entry,"project"));var path=S(entry,"path");
                var id=IO.GetFileNameWithoutExtension(name).Substring("recovery-".Length);
                if(id.Length!=32||S(p,"format")!="cmclab")continue;
                bool unchanged=S(entry,"base")==FileRevision(path);
                var answer=MessageBox.Show(this,"Restore "+S(D(Get(p,"metadata")),"name")+" from "+S(entry,"utc")+"?\n"+path+
                    (unchanged?"":"\nThe original changed. Save to another file to keep both versions.")+
                    "\nYes restores this revision. No discards it. Cancel leaves it for later.","Project recovery",MessageBoxButton.YesNoCancel);
                if(answer==MessageBoxResult.Cancel)break;
                if(answer==MessageBoxResult.No){File.Delete(name);File.Delete(name+".bak");continue;}
                ReplaceProject(p);
                recoveryId=id;currentFile=String.IsNullOrEmpty(path)?null:path;savedRevision=S(entry,"base");
                dirty=true;Show("Graph");SetStatus("Restored "+S(entry,"utc"));break;
            }catch(Exception ex){SetStatus(ex.Message);}
        }
    }
    void SetupDocuments(){
        recoveryId=Guid.NewGuid().ToString("N");
        if(!smokeMode){
            Recover();
            var timer=new DispatcherTimer{Interval=TimeSpan.FromSeconds(30)};
            timer.Tick+=(s,e)=>{try{Autosave();}catch(Exception ex){SetStatus("Recovery failed. "+ex.Message);}};
            timer.Start();
        }
        Closing+=(s,e)=>{
            if(busy){SetStatus("Wait for this task or cancel the active build.");e.Cancel=true;return;}
            try{if(!CanReplace()){e.Cancel=true;return;}Retire();}catch(Exception ex){SetStatus(ex.Message);e.Cancel=true;}
        };
        PreviewKeyDown+=KeyCommand;
    }
    void SaveTo(string path){
        CommitEdit();
        if(String.Equals(currentFile,path,StringComparison.OrdinalIgnoreCase)&&FileRevision(path)!=savedRevision)
            throw new Exception("This project changed on disk. Use Save As to keep both revisions.");
        WithSnapshot("save-as",path);
        currentFile=path;savedRevision=FileRevision(path);dirty=false;Retire();
        UpdateTitle();SetStatus("Saved "+path);
    }
    void LoadProject(string path){
        Obj loaded;
        try{loaded=Engine("open",path);}
        catch(Exception ex){
            var raw=new TextBox{Text=File.ReadAllText(path),IsReadOnly=true,TextWrapping=TextWrapping.Wrap,
                VerticalScrollBarVisibility=ScrollBarVisibility.Auto};
            var view=new DockPanel();var note=T("Read-only project. "+ex.Message,16,accent,true);
            DockPanel.SetDock(note,Dock.Top);view.Children.Add(note);view.Children.Add(raw);
            new Window{Owner=this,Title="Original project data",Width=850,Height=640,Background=bg,Content=view}.ShowDialog();
            return;
        }
        if(!CanReplace())return;
        ReplaceProject(loaded);currentFile=path;savedRevision=FileRevision(path);
    }
    IEnumerable<Obj> SettingUses(string id){
        return L(project["graphs"]).Select(D).SelectMany(g=>L(g["nodes"]).Select(D))
            .Select(n=>D(Get(n,"params"))).Where(p=>S(p,"setting")==id);
    }
    void RenameOption(Obj option,string id){
        if(!System.Text.RegularExpressions.Regex.IsMatch(id,@"\A[a-z0-9_-]{1,96}\z")||
            L(project["settings"]).Select(D).Any(s=>S(s,"id")==id))throw new Exception("Use an unused lowercase option ID.");
        var refs=SettingUses(S(option,"id")).ToList();Mark();option["id"]=id;
        foreach(var p in refs)p["setting"]=id;
    }
    int WidthOf(string kind,int start){
        return kind=="colour"?4:kind=="vector"?3:kind=="search"?12-start:1;
    }
    void AddControl(Obj page,string kind){
        var fields=L(D(project["tools"])["pages"]).Select(D).SelectMany(p=>L(p["fields"]).Select(D)).ToList();
        var f=O("id","field_"+Guid.NewGuid().ToString("N").Substring(0,6),"type",kind,"label","New "+kind);
        if(kind=="button"){
            int action=Enumerable.Range(1,65531).First(i=>!fields.Any(other=>Num(other,"action")==i));
            f["action"]=action;
        }else if(kind!="text"){
            var taken=new HashSet<int>();
            foreach(var field in fields.Where(x=>x.ContainsKey("argument"))){
                int slot=(int)Num(field,"argument");
                for(int i=slot;i<Math.Min(12,slot+WidthOf(S(field,"type"),slot));i++)taken.Add(i);
            }
            int free=-1;
            foreach(int slot in Enumerable.Range(2,10).Concat(new[]{0,1})){
                int width=WidthOf(kind,slot);
                if(slot+width<=12&&!Enumerable.Range(slot,width).Any(taken.Contains)){free=slot;break;}
            }
            if(free<0)throw new Exception("No argument span available. Free an unused control first.");
            f["argument"]=free;
            if(kind=="number"||kind=="integer"){f["min"]=0;f["max"]=10;f["default"]=5;}
            if(kind=="enum"){f["choices"]=new List<object>{"Off","On"};f["default"]=0;}
        }
        Mark();L(page["fields"]).Add(f);Show("Tools UI");
    }
    void GoTo(string graph,string id){
        CancelWire();graphId=graph;selected=id;Show("Graph");
        Border b;if(id!=null&&nodeViews.TryGetValue(id,out b))Dispatcher.BeginInvoke(new Action(()=>b.BringIntoView()));
    }
    void Route(Obj field,bool create){
        string id=S(field,"action");
        var reply=create?WithSnapshot("handler",id,"--create"):WithSnapshot("handler",id);
        if(create){var changed=D(reply["project"]);if(Serialize(changed)!=Serialize(project)){Mark();project=changed;}}
        GoTo(S(reply,"graph"),S(reply,"node"));
    }
    void CancelBuild(){
        if(cancelFile!=null){File.WriteAllText(cancelFile,"cancel");SetStatus("Stopping compiler…");}
    }
    async Task CompileCurrent(){
        if(busy)return;
        string file=Snapshot(),output=IO.Combine(work,"builds"),id=S(project,"projectId");
        string cancel=IO.Combine(work,Guid.NewGuid().ToString("N")+".cancel");
        int owner=generation;bool map=includeSourceMap;cancelFile=cancel;
        var timer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(200)};
        timer.Tick+=(s,e)=>{try{if(File.Exists(cancel+".stage"))SetStatus("Build · "+File.ReadAllText(cancel+".stage"));}catch(IOException){}};
        timer.Start();
        try{
            var args=new List<string>{"build",file,output,"--cancel",cancel};if(map)args.Add("--source-map");
            await RunAsync(()=>Engine(args.ToArray()),r=>{
                string receipt=IO.Combine(S(r,"path"),"receipt.json");
                if(S(r,"status")=="inspected")inspected[id]=receipt;
                if(owner!=generation||S(project,"projectId")!=id)return;
                latestAttempt=receipt;
                if(S(r,"status")=="inspected")lastReceipt=receipt;
                if(screen=="Build")Show("Build");
                SetStatus(S(r,"status")+" · "+S(r,"error","Inspected package available"));
            });
        }finally{timer.Stop();cancelFile=null;File.Delete(file);File.Delete(cancel);File.Delete(cancel+".stage");}
    }
    async void CheckGraph(){
        if(busy)return;
        string file=null;int owner=generation;
        try{
            file=Snapshot();
            await RunAsync(()=>Engine("validate",file),result=>{
                if(owner!=generation)return;
                var issues=L(Get(result,"issues")).Select(D).ToList();
                SetStatus(issues.Count(x=>S(x,"severity")=="error")+" errors");
                var list=Column();
                var dialog=new Window{Title="Graph checks",Width=730,Height=420,Owner=this,Background=bg,Content=Scroll(list)};
                foreach(var issue in issues){
                    string target=String.Join(" / ",new[]{"graph","node","pin"}.Select(k=>S(issue,k)).Where(x=>x!=""));
                    var message=S(issue,"severity")+"   "+target+"\n"+S(issue,"message");
                    if(S(issue,"node")!="")list.Children.Add(B(message,()=>{dialog.Close();GoTo(S(issue,"graph"),S(issue,"node"));}));
                    else list.Children.Add(T(message,14,cream));
                }
                dialog.ShowDialog();
            });
        }catch(Exception ex){SetStatus(ex.Message);}finally{if(file!=null)File.Delete(file);}
    }
    async Task<Obj> SnapshotJob(string command,params string[] args){
        string f=Snapshot();
        try{return await Task.Run(()=>Engine(new[]{command,f}.Concat(args).ToArray()));}
        finally{File.Delete(f);}
    }
    void DocumentSmoke(string report){
        var dir=IO.Combine(IO.GetDirectoryName(report),"native-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);var file=IO.Combine(dir,"test.cmclab");
        var box=Box("old",v=>{Mark();Meta["name"]=v;});box.Text="Focused edit";SaveTo(file);
        if(S(D(Engine("open",file)["metadata"]),"name")!="Focused edit")throw new Exception("Focused edit lost");
        var invalid=Box("2",v=>Value(v,"int"));invalid.Text="bad";
        bool stopped=false;try{CommitEdit();}catch{stopped=true;}
        if(!stopped||edited!=invalid)throw new Exception("Invalid number accepted");
        invalid.Text="3";CommitEdit();
        RenameOption(D(L(project["settings"])[0]),"count");
        if(!SettingUses("count").Any())throw new Exception("Stale option references");
        Autosave();if(!File.Exists(Recovery))throw new Exception("Missing recovery");
        Save();if(File.Exists(Recovery))throw new Exception("Stale recovery");
        Directory.CreateDirectory(IO.Combine(dir,"assets"));
        File.WriteAllText(IO.Combine(dir,"assets","probe.txt"),"ok");
        L(project["resources"]).Add(O("id","test","path","assets/probe.txt"));
        var moved=IO.Combine(dir,"moved","copy.cmclab");
        SaveTo(moved);
        if(!File.Exists(IO.Combine(dir,"moved","assets","probe.txt")))throw new Exception("Lost asset");
        var conflict=IO.Combine(dir,"conflict");Directory.CreateDirectory(IO.Combine(conflict,"assets"));
        File.WriteAllText(IO.Combine(conflict,"assets","probe.txt"),"different");
        bool refused=false;try{SaveTo(IO.Combine(conflict,"copy.cmclab"));}catch{refused=true;}
        if(!refused||currentFile!=moved)throw new Exception("Failed Save As changed association");
        ReplaceProject(Engine("new","race-practice"));
        var page=D(L(D(project["tools"])["pages"])[0]);AddControl(page,"button");
        var fourth=D(L(page["fields"]).Last());if(Num(fourth,"action")!=4)throw new Exception("Conflicting action");
        Route(fourth,true);
        if(!D(WithSnapshot("preview")["files"]).ContainsKey("main.c"))throw new Exception("Fourth route failed");
    }
}
}
