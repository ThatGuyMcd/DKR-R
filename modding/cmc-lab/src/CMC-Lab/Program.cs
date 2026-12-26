using System;
using System.Collections.Generic;
using System.Linq;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;
using Microsoft.Win32;
using IO = System.IO.Path;
using Obj = System.Collections.Generic.Dictionary<string, object>;

namespace CmcLab {
public static class Program {
    [STAThread] public static int Main(string[] args) {
        bool smoke=args.Length==2 && args[0]=="--smoke-test";
        try { var app=new Application();var win=new LabWindow(smoke);
            if(smoke){win.Smoke(args[1]);return 0;}return app.Run(win);
        } catch(Exception e) {
            if(smoke) File.WriteAllText(args[1],e.ToString());
            else MessageBox.Show("CMC Lab could not start. Re-extract the complete release folder.\n"+e.Message,"CMC Lab");
            return 1;
        }
    }
}
public partial class LabWindow: Window {
    readonly SolidColorBrush bg=Brush("#0B1F2E"), shell=Brush("#081B28"), panel=Brush("#102C3C"), line=Brush("#315164"), cream=Brush("#FFF2C7"), accent=Brush("#FFC76C"), muted=Brush("#A3BECB"), text=Brush("#E7F0F4");
    static SolidColorBrush Brush(string s) { return (SolidColorBrush)new BrushConverter().ConvertFromString(s); }
    readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=16*1024*1024,RecursionLimit=100};
    readonly string root; readonly string python; readonly string work;
    Obj project, catalog; Dictionary<string,Obj> defs=new Dictionary<string,Obj>();
    string currentFile, screen="Home", selected, pendingNode,pendingPin, graphId="main", lastReceipt; bool busy,dirty,includeSourceMap; double zoom=1;
    readonly Stack<string> undo=new Stack<string>(),redo=new Stack<string>();
    Grid body; TextBlock crumb,status; Canvas canvas; StackPanel inspector,palette; ScrollViewer graphScroll; readonly Dictionary<string,Point> pins=new Dictionary<string,Point>();
    readonly List<UIElement> wires=new List<UIElement>(); readonly Dictionary<string,Border> nodeViews=new Dictionary<string,Border>();
    static Obj D(object v) { return v as Obj ?? new Obj(); }
    static List<object> L(object v) { return v as List<object> ?? new List<object>(); }
    static object Get(Obj o,string k,object fallback=null) { object v;return o.TryGetValue(k,out v)?v:fallback; }
    static string S(Obj o,string k,string f="") { return Convert.ToString(Get(o,k,f),CultureInfo.InvariantCulture); }
    static double Num(Obj o,string k,double f=0){double d;return Double.TryParse(S(o,k),NumberStyles.Float,CultureInfo.InvariantCulture,out d)?d:f;}
    static bool Bool(Obj o,string k){return Get(o,k) is bool && (bool)o[k];}
    static Obj O(params object[] kv){var d=new Obj();for(int i=0;i+1<kv.Length;i+=2)d[(string)kv[i]]=kv[i+1];return d;}
    object Normalize(object o) { var d=o as Obj; if(d!=null)return d.ToDictionary(x=>x.Key,x=>Normalize(x.Value));var a=o as object[];if(a!=null)return a.Select(Normalize).ToList();return o; }
    Obj Parse(string s){return D(Normalize(json.DeserializeObject(s)));}
    string Serialize(Obj o){return json.Serialize(o);}
    Obj Graph { get { var graphs=L(Get(project,"graphs"));return graphs.Select(D).FirstOrDefault(g=>S(g,"id")==graphId)??D(graphs.FirstOrDefault()); } }
    List<object> Nodes {get{return L(Get(Graph,"nodes"));}} List<object> Edges {get{return L(Get(Graph,"edges"));}}
    Obj Meta {get{return D(Get(project,"metadata"));}} Obj Target {get{return D(Get(project,"target"));}}
    static string LocateRoot(){var d=new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory);while(d!=null){if(File.Exists(IO.Combine(d.FullName,"cmclab.py")))return d.FullName;d=d.Parent;}throw new FileNotFoundException("Could not find CMC Lab engine. Keep bin next to cmclab.py.");}
    static string Quote(string s) {
        var b=new StringBuilder();b.Append('"');int slash=0;
        foreach(char c in s){if(c=='\\'){slash++;continue;}if(c=='"'){b.Append('\\',slash*2+1);b.Append(c);}else{b.Append('\\',slash);b.Append(c);}slash=0;}
        b.Append('\\',slash*2);b.Append('"');return b.ToString();
    }
    Obj Engine(params string[] args){
        var si=new ProcessStartInfo(python){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,WorkingDirectory=root};
        si.Arguments=String.Join(" ",(python.EndsWith("py.exe",StringComparison.OrdinalIgnoreCase)||python=="py"?new[]{"-3","-B",IO.Combine(root,"cmclab.py")}:new[]{"-B",IO.Combine(root,"cmclab.py")}).Concat(args).Select(Quote));
        using(var p=Process.Start(si)){var output=p.StandardOutput.ReadToEndAsync();var errors=p.StandardError.ReadToEndAsync();p.WaitForExit();Task.WaitAll(output,errors);
            Obj result;try{result=Parse(output.Result);}catch{throw new Exception("Engine error: "+errors.Result+" "+output.Result);}
            if(p.ExitCode!=0||result.ContainsKey("error")&& !result.ContainsKey("status"))throw new Exception(S(result,"error",errors.Result));return result;}
    }
    void Safe(Action a){try{a();}catch(Exception e){MessageBox.Show(this,e.Message,"CMC Lab",MessageBoxButton.OK,MessageBoxImage.Warning);SetStatus(e.Message);}}
    async Task RunAsync(Func<Obj> operate,Action<Obj> done){if(busy)return;busy=true;SetStatus("Working…");try{var r=await Task.Run(operate);done(r);}catch(Exception e){MessageBox.Show(this,e.Message,"CMC Lab");SetStatus(e.Message);}finally{busy=false;}}
    public LabWindow(bool smoke=false){
        root=LocateRoot();string bundled=IO.Combine(root,"tools","python","python.exe");if(Directory.Exists(IO.Combine(root,"tools"))&&!File.Exists(bundled))throw new FileNotFoundException("Bundled Python is missing.");python=File.Exists(bundled)?bundled:(Environment.GetEnvironmentVariable("CMC_LAB_PYTHON")??"py");work=IO.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"CMC Lab");smokeMode=smoke;if(smoke)work=IO.Combine(IO.GetTempPath(),"lab-smoke-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(work);
        Title="CMC Lab — Custom Magic Code Lab";Width=Math.Min(1460,SystemParameters.WorkArea.Width);Height=Math.Min(940,SystemParameters.WorkArea.Height);
        MinWidth=520;MinHeight=600;Background=bg;Foreground=text;FontFamily=new FontFamily("Segoe UI");FontSize=13;
        WindowStartupLocation=WindowStartupLocation.CenterScreen;UseLayoutRounding=true;
        try{catalog=Engine("catalog");foreach(var n in L(Get(catalog,"nodes")).Select(D))defs[S(n,"id")]=n;project=Engine("new","starting-bananas");}
        catch(Exception e){if(smoke||File.Exists(bundled))throw;catalog=O("nodes",new List<object>(),"templates",new List<object>());project=O("metadata",O("name","Engine unavailable"),"graphs",new List<object>());MessageBox.Show("Python 3.11+ and the included CMC Lab engine are required. "+e.Message);}
        BuildShell();Show(defs.Count>0?"Graph":"Home");SetupDocuments();
    }
    public void Smoke(string report) {
        if(defs.Count!=70)throw new Exception("Node catalogue did not load");
        var status=Engine("doctor");if(!Bool(status,"ready")||S(status,"source")!="bundled")throw new Exception("Bundled tools not ready: "+Serialize(status));
        if(!D(Get(WithSnapshot("preview"),"files")).ContainsKey("main.c"))throw new Exception("Source preview not generated");
        foreach(var tab in new[]{"Home","Graph","Settings","Tools UI","Library","Build","Expert"}) {
            Show(tab);Measure(new Size(1520,960));Arrange(new Rect(0,0,1520,960));UpdateLayout();
            if(tab=="Graph"&&(nodeViews.Count!=6||wires.Count!=6))throw new Exception("Starter graph/wires not rendered");
            if(body.Children.Count==0)throw new Exception("Empty tab: "+tab);
        }
        StudioSmoke(report);
        DocumentSmoke(IO.GetFullPath(report));
        File.WriteAllText(report,"PASS: WPF construction, eight screens, 70 nodes, starter graph, launcher layouts, slider, disconnect, repair, undo, bundled tools, pending edit, invalid number, option rename, autosave retirement, relocation, failed copy rollback, fourth action.");
    }
    TextBlock T(string s,double size=13,Brush clr=null,bool bold=false){return new TextBlock{Text=s,FontSize=size,Foreground=clr??text,FontWeight=bold?FontWeights.SemiBold:FontWeights.Normal,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,3,0,3)};}
    Button B(string s,Action click,bool gold=false){var b=new Button{Content=s,Padding=new Thickness(13,8,13,8),Margin=new Thickness(3),Background=gold?accent:panel,Foreground=gold?shell:text,BorderBrush=gold?accent:line,BorderThickness=new Thickness(1),Cursor=Cursors.Hand};b.Click+=(o,e)=>Safe(click);return b;}
    TextBox Box(string s,Action<string> changed=null,bool multi=false){var b=new TextBox{Text=s,Foreground=text,Background=shell,BorderBrush=line,Padding=new Thickness(8),Margin=new Thickness(0,3,0,8),AcceptsReturn=multi,VerticalScrollBarVisibility=multi?ScrollBarVisibility.Auto:ScrollBarVisibility.Disabled,TextWrapping=multi?TextWrapping.Wrap:TextWrapping.NoWrap};if(changed!=null)Track(b,changed);return b;}
    StackPanel Column(double width=Double.NaN){var p=new StackPanel{Margin=new Thickness(12)};if(!Double.IsNaN(width))p.Width=width;return p;}
    StackPanel Row(){return new StackPanel{Orientation=Orientation.Horizontal};}
    ScrollViewer Scroll(UIElement ui){return new ScrollViewer{Content=ui,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};}
    Border Panel(UIElement ui){return new Border{Child=ui,BorderBrush=line,BorderThickness=new Thickness(1),Background=panel,CornerRadius=new CornerRadius(7),Margin=new Thickness(6)};}
    void SetStatus(string s){if(status!=null)status.Text=s;}
    void Show(string s){
        if(screen!=s)CancelWire();
        screen=s;
        RefreshChrome();
        body.Children.Clear();
        if(s=="Home")Home();else if(s=="Graph")GraphView();else if(s=="Settings")Settings();
        else if(s=="Tools UI")Tools();else if(s=="Library")Library();else if(s=="Build")BuildView();else if(s=="Assets")AssetStudio();else Expert();
    }
    void Mark(){undo.Push(Serialize(project));if(undo.Count>100){var a=undo.Take(100).Reverse().ToArray();undo.Clear();foreach(var v in a)undo.Push(v);}redo.Clear();dirty=true;if(crumb!=null)crumb.Text=S(Meta,"name")+" *";}
    void Undo(){CancelWire();if(undo.Count==0)return;redo.Push(Serialize(project));project=Parse(undo.Pop());dirty=true;selected=null;Show(screen);}
    void Redo(){CancelWire();if(redo.Count==0)return;undo.Push(Serialize(project));project=Parse(redo.Pop());dirty=true;selected=null;Show(screen);}
    void ReplaceProject(Obj p){
        Retire();recoveryId=Guid.NewGuid().ToString("N");generation++;project=p;currentFile=null;savedRevision="";
        selected=null;CancelWire();graphId=S(D(Get(p,"editor")),"activeGraphId","main"); detailed=false;
        undo.Clear();redo.Clear();dirty=false;latestAttempt=null;inspected.TryGetValue(S(project,"projectId"),out lastReceipt);Show("Graph");
    }
    bool CanReplace(){CommitEdit();return !dirty||MessageBox.Show(this,"Discard unsaved changes?","CMC Lab",MessageBoxButton.YesNo)==MessageBoxResult.Yes;}
    void New(string template){if(!CanReplace())return;var p=Engine("new",template);
        if(S(p,"mode")!="source"){var m=D(p["metadata"]);var id=S(m,"id");m["id"]=id.Substring(0,Math.Min(87,id.Length))+"_"+S(p,"projectId").Substring(0,8);}
        ReplaceProject(p);}
    void Save(){CommitEdit();if(currentFile==null){SaveAs();return;}SaveTo(currentFile);}
    void SaveAs(){CommitEdit();var d=new SaveFileDialog{Filter="CMC Lab project (*.cmclab)|*.cmclab",DefaultExt=".cmclab",FileName=S(Meta,"id","mod")+".cmclab"};if(d.ShowDialog()==true)SaveTo(d.FileName);}
    static void Atomic(string file,string value){string tmp=file+".tmp-"+Guid.NewGuid().ToString("N");File.WriteAllText(tmp,value,new UTF8Encoding(false));try{if(File.Exists(file))File.Replace(tmp,file,file+".bak",true);else File.Move(tmp,file);}finally{if(File.Exists(tmp))File.Delete(tmp);}}
    void Open(){var d=new OpenFileDialog{Filter="CMC Lab (*.cmclab)|*.cmclab"};if(d.ShowDialog()==true){if(new FileInfo(d.FileName).Length>8*1024*1024)throw new Exception("Project too large.");LoadProject(d.FileName);}}
    string Snapshot(){CommitEdit();string dir=currentFile==null?work:IO.GetDirectoryName(currentFile);var path=IO.Combine(dir,".cmclab-snapshot-"+Guid.NewGuid().ToString("N")+".cmclab");File.WriteAllText(path,Serialize(project),new UTF8Encoding(false));return path;}
    Obj WithSnapshot(string command,params string[] args){string f=Snapshot();try{return Engine(new[]{command,f}.Concat(args).ToArray());}finally{File.Delete(f);}}
    void Home(){QuickCreate();}
    void TemplateRows(StackPanel page){foreach(var t in L(Get(catalog,"templates")).Select(D)){var c=Column();c.Children.Add(T(S(t,"name"),19,cream,true));c.Children.Add(T(S(t,"description"),13,muted));string id=S(t,"id");c.Children.Add(B(S(t,"mode")=="source"?"Open SDK source":"Create graph",()=>New(id)));page.Children.Add(Panel(c));}}
    void Library(){var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Node & Template Library",30,cream,true));page.Children.Add(T("Starter projects and unmodified SDK example source.",14,muted));TemplateRows(page);foreach(var grp in defs.Values.GroupBy(x=>S(x,"category"))){page.Children.Add(T(grp.Key,20,cream,true));foreach(var d in grp){page.Children.Add(T(S(d,"name")+" — "+S(d,"help"),13,muted));}}}
    void GraphView(){
        if(S(project,"mode")=="source"){var c=Column();body.Children.Add(c);c.Children.Add(T("Source-first SDK example",24,cream,true));c.Children.Add(T("This SDK example is not an editable graph. Inspect it in Expert or build explicitly.",14,muted));c.Children.Add(B("Expert Source",()=>Show("Expert")));c.Children.Add(B("Build .NRM",()=>{Show("Build");StartBuild();},true));c.Children.Add(B("Asset replacements",()=>Show("Assets")));return;}
        GraphWorkspace();
    }
    void FillPalette(string search){palette.Children.Clear();foreach(var group in defs.Values.Where(d=>(S(d,"name")+" "+S(d,"category")).IndexOf(search,StringComparison.OrdinalIgnoreCase)>=0).GroupBy(d=>S(d,"category"))){palette.Children.Add(T(group.Key,13,accent,true));foreach(var d in group){string id=S(d,"id");var b=B(S(d,"name"),()=>AddNode(id));b.ToolTip=S(d,"help");palette.Children.Add(b);}}}
    void AddNode(string type){
        Mark();var d=defs[type];var pars=D(Get(d,"params")).ToDictionary(a=>a.Key,a=>Get(D(a.Value),"default"));
        var id=Guid.NewGuid().ToString("N");
        double x=Nodes.Select(D).Select(n=>Num(n,"x")+286).DefaultIfEmpty(24).Max();
        Nodes.Add(O("id",id,"type",type,"version",1,"x",x,"y",24,"params",pars,"literals",new Obj()));
        selected=id;CancelWire();Show("Graph");
    }
    Brush PinColor(string type){return type=="exec"?cream:type=="bool"?Brush("#FF8584"):type=="text"?Brush("#C2A7EF"):type=="racer"||type=="handle"?Brush("#87B8FF"):Brush("#FFBD39");}
    void Connect(string id,string pin){if(pendingNode==null)return;var a=Nodes.Select(D).First(n=>S(n,"id")==pendingNode);var b=Nodes.Select(D).First(n=>S(n,"id")==id);string t=S(D(Get(defs[S(a,"type")],"outputs")),pendingPin),u=S(D(Get(defs[S(b,"type")],"inputs")),pin);if(t!=u||id==pendingNode)throw new Exception("Incompatible connection "+t+" → "+u);var replaced=Edges.Select(D).Where(e=>S(e,"to")==id&&S(e,"in")==pin||t=="exec"&&S(e,"from")==pendingNode&&S(e,"out")==pendingPin).ToArray();if(replaced.Length>0&&MessageBox.Show(this,"Replace "+String.Join(", ",replaced.Select(e=>S(e,"from")+"."+S(e,"out")+" → "+S(e,"to")+"."+S(e,"in")))+"?","Change wire",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;Mark();Edges.RemoveAll(e=>S(D(e),"to")==id&&S(D(e),"in")==pin||t=="exec"&&S(D(e),"from")==pendingNode&&S(D(e),"out")==pendingPin);Edges.Add(O("from",pendingNode,"out",pendingPin,"to",id,"in",pin));pendingNode=null;pendingPin=null;DrawGraph();Properties();}
    void DeleteNode(){CancelWire();if(selected==null)return;Mark();Nodes.RemoveAll(n=>S(D(n),"id")==selected);Edges.RemoveAll(e=>S(D(e),"from")==selected||S(D(e),"to")==selected);selected=null;pendingNode=null;Show("Graph");}
    void Field(StackPanel c,string label,string value,Action<string> set){c.Children.Add(T(label,12,muted));c.Children.Add(Box(value,set));}
    void Choice(StackPanel c,string label,IEnumerable<string> choices,string current,Action<string> change){c.Children.Add(T(label,12,muted));var combo=new ComboBox{ItemsSource=choices.ToList(),SelectedItem=current,Margin=new Thickness(0,3,0,8),Padding=new Thickness(5)};combo.SelectionChanged+=(o,e)=>{if(combo.SelectedItem!=null)Safe(()=>change(combo.SelectedItem.ToString()));};c.Children.Add(combo);}
    object Value(string s,string typ){if(typ=="number"){double v;if(!Double.TryParse(s,NumberStyles.Float,CultureInfo.InvariantCulture,out v)||Double.IsNaN(v)||Double.IsInfinity(v))throw new Exception("Enter a finite number");return v;}if(typ=="int"){int v;if(!Int32.TryParse(s,out v))throw new Exception("Enter an integer");return v;}if(typ=="bool"){bool v;if(!Boolean.TryParse(s,out v))throw new Exception("Enter true or false");return v;}return s;}
    void Properties(){
        if(Compact){RecipeInspector();return;}
        GeneralInspector();
    }
    void GeneralInspector(){
        if(inspector==null)return;inspector.Children.Clear();inspector.Children.Add(T("NODE PROPERTIES",13,cream,true));var n=Nodes.Select(D).FirstOrDefault(v=>S(v,"id")==selected);if(n==null){inspector.Children.Add(T("Select a node. Click an output, then an input, to wire. Right-click a wire to remove it.",14,muted));return;}Obj d=defs[S(n,"type")];inspector.Children.Add(T(S(d,"name"),21,cream,true));inspector.Children.Add(T(S(d,"help"),13,muted));inspector.Children.Add(T("Parameters",15,cream,true));
        foreach(var pair in D(Get(d,"params"))){string key=pair.Key;var spec=D(pair.Value);string typ=S(spec,"type");var p=D(Get(n,"params"));string val=S(p,key,Convert.ToString(Get(spec,"default"),CultureInfo.InvariantCulture));
            Action<string> setter=(v)=>{object parsed=Value(v,typ);if(!Object.Equals(Get(p,key),parsed)){Mark();p[key]=parsed;}};
            if(typ=="enum")Choice(inspector,key,L(Get(spec,"choices")).Select(x=>x.ToString()),val,setter);
            else if(typ=="setting"||typ=="variable")Choice(inspector,key,L(Get(project,typ=="setting"?"settings":"variables")).Select(x=>S(D(x),"id")),val,setter);
            else if(typ=="bool")Choice(inspector,key,new[]{"true","false"},val.ToLowerInvariant(),setter);
            else Field(inspector,key,val,setter);
        }
        inspector.Children.Add(T("Input literals",15,cream,true));foreach(var pair in D(Get(d,"inputs"))){string pin=pair.Key,typ=Convert.ToString(pair.Value);if(typ=="exec")continue;var linked=Edges.Select(D).FirstOrDefault(e=>S(e,"to")==selected&&S(e,"in")==pin);
            if(linked!=null){inspector.Children.Add(T(pin+" ← "+S(linked,"from")+"."+S(linked,"out"),12,muted));inspector.Children.Add(B("Disconnect "+pin,()=>{Mark();Edges.Remove(linked);DrawWires();Properties();}));}
            else if(typ=="racer"||typ=="handle")inspector.Children.Add(T(pin+" — requires a scoped connection",12,accent));
            else {var lit=D(Get(n,"literals"));Field(inspector,pin+" ("+typ+")",S(lit,pin),v=>{var val=Value(v,typ);if(!Object.Equals(Get(lit,pin),val)){Mark();lit[pin]=val;}});}
        }
        inspector.Children.Add(T("SDK requirements",15,cream,true));foreach(var p in D(Get(d,"requires")))inspector.Children.Add(T(p.Key+" v"+p.Value,12,muted));
    }
    void ValidateGraph(){CheckGraph();}
    void Settings(){
        var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Settings Designer",30,cream,true));page.Children.Add(T("Project SDK "+S(project,"sdk"),15,teal,true));
        if(S(project,"sdk")=="2.1")page.Children.Add(B("Upgrade to SDK 2.2",()=>{Mark();project["sdk"]="2.2";Show("Settings");}));
        page.Children.Add(T("Project identity and options exposed to DKR-R players.",14,muted));if(S(project,"mode")=="source"){page.Children.Add(T("Source-first example retains its original SDK manifest. Open Expert to inspect or export.",14,accent));return;}var md=Meta;
        foreach(var k in new[]{"name","id","version","description","minimumVersion"}){string key=k;Field(page,key,S(md,key),v=>{if(S(md,key)!=v){Mark();md[key]=v;}});}
        Field(page,"Author",String.Join(", ",L(Get(md,"authors"))),v=>{Mark();md["authors"]=v.Split(',').Select(x=>(object)x.Trim()).ToList();});
        Choice(page,"Profile",new[]{"compact","standard","large"},S(Target,"profile"),v=>{Mark();Target["profile"]=v;});
        Choice(page,"Development session",new[]{"false","true"},Bool(Target,"development")?"true":"false",v=>{Mark();Target["development"]=v=="true";});
        Choice(page,"Target ROM revisions",new[]{"Both US revisions","US v1.0 only","US v1.1 only"},L(Get(Target,"revisions")).Count==2?"Both US revisions":L(Get(Target,"revisions")).Contains("us.v77")?"US v1.0 only":"US v1.1 only",v=>{Mark();Target["revisions"]=v=="Both US revisions"?new List<object>{"us.v77","us.v80"}:new List<object>{v=="US v1.0 only"?"us.v77":"us.v80"};});
        Field(page,"Dependencies (comma separated)",String.Join(", ",L(Get(project,"dependencies"))),v=>{Mark();project["dependencies"]=v.Split(new[]{char.Parse(",")},StringSplitOptions.RemoveEmptyEntries).Select(x=>(object)x.Trim()).ToList();});
        page.Children.Add(T("Mod options",22,cream,true));var r=Row();foreach(var kind in new[]{"number","enum","string"}){string k=kind;r.Children.Add(B("+ "+kind,()=>{Mark();var s=O("id","option_"+Guid.NewGuid().ToString("N").Substring(0,6),"name","New option","kind",k,"live",false);if(k=="number"){s["min"]=0;s["max"]=10;s["default"]=5;}else if(k=="enum"){s["options"]=new List<object>{"Off","On"};s["default"]="Off";}else s["default"]="";L(project["settings"]).Add(s);Show("Settings");}));}page.Children.Add(r);
        foreach(var s in L(Get(project,"settings")).Select(D)){var p=Column();p.Children.Add(T(S(s,"name"),20,cream,true));foreach(var k in new[]{"id","name","default","min","max"}.Where(s.ContainsKey)){string key=k;Field(p,key,S(s,key),v=>{object val=S(s,"kind")=="number"&&(key=="default"||key=="min"||key=="max")?Value(v,"number"):v;if(!Object.Equals(Get(s,key),val)){if(key=="id")RenameOption(s,v);else{Mark();s[key]=val;}}});}
            if(S(s,"kind")=="enum")Field(p,"Enum choices (| separated)",String.Join("|",L(Get(s,"options"))),v=>{Mark();s["options"]=v.Split('|').Select(x=>(object)x.Trim()).ToList();});
            if(S(s,"kind")!="string")Choice(p,"Allow live changes",new[]{"false","true"},Bool(s,"live")?"true":"false",v=>{Mark();s["live"]=v=="true";});
            p.Children.Add(B("Remove option",()=>{if(SettingUses(S(s,"id")).Any())throw new Exception("Reconnect the nodes using this option before removing it.");Mark();L(project["settings"]).Remove(s);Show("Settings");}));page.Children.Add(Panel(p));
        }
        page.Children.Add(T("Numeric variables",22,cream,true));page.Children.Add(B("+ Variable",()=>{Mark();L(project["variables"]).Add(O("id","var_"+Guid.NewGuid().ToString("N").Substring(0,6),"default",0));Show("Settings");}));
        foreach(var v in L(Get(project,"variables")).Select(D)){var p=Column();Field(p,"Variable ID",S(v,"id"),x=>{Mark();v["id"]=x;});Field(p,"Default",S(v,"default"),x=>{Mark();v["default"]=Value(x,"number");});p.Children.Add(B("Remove",()=>{Mark();L(project["variables"]).Remove(v);Show("Settings");}));page.Children.Add(Panel(p));}
        page.Children.Add(T("Managed resources",22,cream,true));page.Children.Add(T("Immutable user-owned files are copied beside the project into assets/. Keep the folder with the project.",13,muted));page.Children.Add(B("+ Add resource",AddResource));
        foreach(var rr in L(Get(project,"resources")).Select(D)){var rc=Column();Field(rc,"Logical ID",S(rr,"id"),v=>{Mark();rr["id"]=v;});rc.Children.Add(T(S(rr,"path"),12,muted));rc.Children.Add(B("Remove declaration",()=>{Mark();L(project["resources"]).Remove(rr);Show("Settings");}));page.Children.Add(Panel(rc));}
    }
    void AddResource(){
        if(currentFile==null){SaveAs();if(currentFile==null)return;}
        var dialog=new OpenFileDialog{Title="Select a user-owned immutable resource"};if(dialog.ShowDialog()!=true)return;
        var f=new FileInfo(dialog.FileName);if(f.Length>32*1024*1024)throw new Exception("Resource exceeds 32 MiB.");
        string filename=System.Text.RegularExpressions.Regex.Replace(f.Name,@"[^a-zA-Z0-9_.-]","_");filename=filename.Replace("..","_");if(filename.Length>75)filename=filename.Substring(0,75);
        filename=Guid.NewGuid().ToString("N").Substring(0,8)+"-"+filename;
        string dir=IO.Combine(IO.GetDirectoryName(currentFile),"assets");Directory.CreateDirectory(dir);var dest=IO.Combine(dir,filename);File.Copy(f.FullName,dest,false);
        string hash;using(var h=System.Security.Cryptography.SHA256.Create())using(var input=File.OpenRead(dest)){hash=BitConverter.ToString(h.ComputeHash(input)).Replace("-","").ToLowerInvariant();}
        Mark();L(project["resources"]).Add(O("id","asset_"+Guid.NewGuid().ToString("N").Substring(0,8),"path","assets/"+filename,"sha256",hash));Show("Settings");
    }
    void Tools(){
        var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Tools UI Designer",30,cream,true));page.Children.Add(T("Development tools use isolated saves and host-authorised actions. Preview is local only.",14,muted));if(S(project,"mode")=="source"){page.Children.Add(T("Source-first SDK example; inspect its tools.json in Expert.",14,accent));return;}var tools=D(Get(project,"tools"));var pages=L(Get(tools,"pages"));
        Field(page,"Tools title",S(tools,"title"),v=>{Mark();tools["title"]=v;});page.Children.Add(B("+ Page",()=>{Mark();pages.Add(O("id","page_"+Guid.NewGuid().ToString("N").Substring(0,6),"label","New page","fields",new List<object>()));Show("Tools UI");},true));
        foreach(var p in pages.Select(D)){var area=Column();Field(area,"Page ID",S(p,"id"),v=>{Mark();p["id"]=v;});Field(area,"Page label",S(p,"label"),v=>{Mark();p["label"]=v;});var row=Row();
            foreach(var typ in new[]{"text","button","number","integer","toggle","enum","search","vector","colour"}){string kind=typ;row.Children.Add(B("+ "+kind,()=>AddControl(p,kind)));}area.Children.Add(row);
            foreach(var f in L(Get(p,"fields")).Select(D)){var field=Column();field.Children.Add(T(S(f,"label")+" · "+S(f,"type"),18,cream,true));foreach(var k in new[]{"id","label","action","argument","min","max","default"}.Where(f.ContainsKey)){string key=k;Field(field,key,S(f,key),v=>{Mark();f[key]=key=="id"||key=="label"?v:Value(v,S(f,"type")=="number"&&(key=="min"||key=="max"||key=="default")?"number":"int");});}if(f.ContainsKey("choices"))Field(field,"Choices (| separated)",String.Join("|",L(f["choices"])),v=>{Mark();f["choices"]=v.Split('|').Select(x=>(object)x).ToList();});if(S(f,"type")=="button"){field.Children.Add(B("Create handler",()=>Route(f,true)));field.Children.Add(B("Go to handler",()=>Route(f,false)));}field.Children.Add(B("Remove field",()=>{Mark();L(p["fields"]).Remove(f);Show("Tools UI");}));area.Children.Add(Panel(field));}
            area.Children.Add(B("Remove page",()=>{Mark();pages.Remove(p);Show("Tools UI");}));page.Children.Add(Panel(area));}
    }
    async void BuildView(){var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Build & Export",30,cream,true));page.Children.Add(T("Validate → Generate C → SDK compile/link/package → Inspect",16,muted));var r=Row();r.Children.Add(B("Build .NRM",StartBuild,true));r.Children.Add(B("Validate",ValidateGraph));r.Children.Add(B("Export source ZIP",ExportSource));r.Children.Add(B("Export inspected NRM",ExportNrm));r.Children.Add(B("Cancel build",CancelBuild));page.Children.Add(r);
        var sourceMap=new CheckBox{Content="Include diagnostic source map",IsChecked=includeSourceMap,Foreground=text,Margin=new Thickness(5,5,0,8),ToolTip="Adds callback source locations for debugging; uses bundled LLVM helpers."};sourceMap.Checked+=(o,e)=>includeSourceMap=true;sourceMap.Unchecked+=(o,e)=>includeSourceMap=false;page.Children.Add(sourceMap);
        page.Children.Add(T("SDK toolchain",20,cream,true));Obj dr;try{dr=smokeMode?Engine("doctor"):await Task.Run(()=>Engine("doctor"));}catch(Exception e){dr=O("errors",new List<object>{e.Message});}
        var conf=D(Get(dr,"tools"));foreach(var k in new[]{"clang","lld","modtool"})page.Children.Add(T(k+" · "+S(D(Get(conf,k)),"path",S(D(Get(conf,k)),"error","Unconfigured")),13,Bool(D(Get(conf,k)),"verified")?Brush("#67D6B5"):accent));
        page.Children.Add(T(Bool(dr,"ready")?"Toolchain ready":"Toolchain unavailable",14,Bool(dr,"ready")?Brush("#67D6B5"):accent,true));foreach(var issue in L(Get(dr,"errors")))page.Children.Add(T(Convert.ToString(issue),13,accent));if(S(dr,"source")=="bundled")page.Children.Add(T("Included tools: no separate setup needed.",13,muted));else page.Children.Add(B("Select trusted Clang, LLD and RecompModTool",PinToolchain));page.Children.Add(T("Build results",22,cream,true));var shown=latestAttempt??lastReceipt;if(lastReceipt!=null)page.Children.Add(T("Inspected export · "+S(Parse(File.ReadAllText(lastReceipt)),"id"),13,cream));if(shown!=null&&File.Exists(shown)){var receipt=Parse(File.ReadAllText(shown));page.Children.Add(T(S(receipt,"status"),20,S(receipt,"status")=="inspected"?Brush("#67D6B5"):accent,true));foreach(var v in L(Get(receipt,"stages")).Select(D))page.Children.Add(T(S(v,"stage")+": "+S(v,"message"),13,muted));var log=Box(S(receipt,"log"),null,true);log.IsReadOnly=true;log.MinHeight=150;page.Children.Add(log);page.Children.Add(B("Open build folder",()=>Process.Start(new ProcessStartInfo(S(receipt,"path")){UseShellExecute=true})));}else page.Children.Add(T("No build yet. Actual SDK tools are required.",14,muted));page.Children.Add(B("Launch DKR-R for manual testing",LaunchGame));
    }
    string ChooseExe(string label){var d=new OpenFileDialog{Title=label,Filter="Executables (*.exe)|*.exe|All files|*.*"};return d.ShowDialog()==true?d.FileName:null;}
    void PinToolchain(){var a=ChooseExe("Select trusted Clang executable");if(a==null)return;var b=ChooseExe("Select trusted LLD executable");if(b==null)return;var c=ChooseExe("Select matching RecompModTool executable");if(c==null)return;if(MessageBox.Show(this,"Pin these exact trusted files for future builds?","Toolchain",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;Engine("pin",a,b,c);Show("Build");}
    async void StartBuild(){
        if(busy)return;if(MessageBox.Show(this,"Compile this project with the pinned SDK toolchain? Guest code will not be executed.","Build",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;
        try{await CompileCurrent();}catch(Exception ex){SetStatus(ex.Message);}
    }
    async void ExportSource(){var d=new SaveFileDialog{Filter="ZIP source (*.zip)|*.zip",FileName=S(Meta,"id","mod")+"-source.zip",OverwritePrompt=true};if(d.ShowDialog()==true){if(File.Exists(d.FileName)){SetStatus("Choose a new filename.");return;}try{await SnapshotJob("export-source",d.FileName);}catch(Exception ex){SetStatus(ex.Message);return;}SetStatus("Source ZIP exported: "+d.FileName);}}
    async void ExportNrm(){
        if(lastReceipt==null){SetStatus("Build and inspect a package first.");return;}
        string path=lastReceipt;int owner=generation;
        try{
            var r=Parse(File.ReadAllText(path));string rev="";
            try{rev=S(await SnapshotJob("revision",includeSourceMap?new[]{"--source-map"}:new string[0]),"revision");}catch{rev="";}
            if(owner!=generation)return;
            if((rev==""||rev!=S(r,"revision"))&&MessageBox.Show(this,"Project changed. Export the older inspected build?","Export",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;
            var d=new SaveFileDialog{Filter="NRM (*.nrm)|*.nrm",FileName=IO.GetFileName(S(D(Get(r,"package")),"path"))};
            if(d.ShowDialog()==true){string dest=d.FileName;await RunAsync(()=>Engine("export-package",path,dest),ok=>SetStatus("Exported inspected NRM"));}
        }catch(Exception ex){SetStatus(ex.Message);}
    }
    void LaunchGame(){var path=ChooseExe("Select your compatible DKR-R executable");if(path!=null&&MessageBox.Show(this,"Launch DKR-R? Import and approve the exported .NRM manually in MODS / HACKS.","Manual testing",MessageBoxButton.YesNo)==MessageBoxResult.Yes)Process.Start(new ProcessStartInfo(path){UseShellExecute=true,WorkingDirectory=IO.GetDirectoryName(path)});}
    async void Expert(){
        var page=Column();body.Children.Add(Scroll(page));
        var bar=new DockPanel();page.Children.Add(bar);
        DockIn(bar,B("Export source ZIP",ExportSource,true),Dock.Right);
        bar.Children.Add(T("EXPERT SOURCE",27,cream,true));
        page.Children.Add(T("Inspect the generated files here. Export the project to edit C in your own editor.",14,muted));
        try{
            var files=D(Get(smokeMode?WithSnapshot("preview"):await SnapshotJob("preview"),"files"));
            var tabs=new WrapPanel{Margin=new Thickness(0,8,0,8)};page.Children.Add(tabs);
            var source=Box("",null,true);source.FontFamily=new FontFamily("Consolas");source.IsReadOnly=true;
            source.Height=285;
            page.Loaded+=(s,e)=>{var pane=page.Parent as ScrollViewer;if(pane!=null){
                Action fit=()=>source.Height=Math.Max(245,pane.ActualHeight-source.TranslatePoint(new Point(0,0),page).Y-12);
                pane.SizeChanged+=(o,args)=>fit();fit();
            }};
            source.HorizontalScrollBarVisibility=ScrollBarVisibility.Auto;
            source.TextWrapping=TextWrapping.NoWrap;source.VerticalScrollBarVisibility=ScrollBarVisibility.Auto;
            Button current=null,mainFile=null;
            foreach(var key in files.Keys){
                var name=key;Button button=null;
                Action choose=()=>{
                    if(current!=null){current.Background=shell;current.Foreground=text;}
                    current=button;button.Background=teal;button.Foreground=shell;
                    source.Text=S(files,name);source.ScrollToHome();
                };
                button=B(name,choose);tabs.Children.Add(button);
                if(name=="main.c")mainFile=button;
                if(current==null)choose();
            }
            var tools=Row();var query=Box("");query.Width=narrow?110:215;query.ToolTip="Find in the selected file";
            Action find=()=>{
                if(String.IsNullOrEmpty(query.Text))return;
                var start=source.SelectionStart+source.SelectionLength;
                var pos=source.Text.IndexOf(query.Text,start,StringComparison.OrdinalIgnoreCase);
                if(pos<0)pos=source.Text.IndexOf(query.Text,StringComparison.OrdinalIgnoreCase);
                if(pos<0){SetStatus("No match in this file");return;}
                source.Focus();source.Select(pos,query.Text.Length);source.ScrollToLine(source.GetLineIndexFromCharacterIndex(pos));
            };
            query.KeyDown+=(sender,e)=>{if(e.Key==Key.Enter){find();e.Handled=true;}};
            tools.Children.Add(query);tools.Children.Add(B("Find next",find));
            tools.Children.Add(B("Copy file",()=>{Clipboard.SetText(source.Text);SetStatus("Copied file");}));
            page.Children.Add(tools);
            if(mainFile!=null&&files.ContainsKey("node-source-map.json")){
                var map=Parse(S(files,"node-source-map.json"));
                var links=Row();
                var nodes=new ComboBox{MinWidth=165,MaxWidth=narrow?215:365,Margin=new Thickness(3),FontSize=14};
                foreach(var pair in map.OrderBy(pair=>Num(D(pair.Value),"start"))){
                    var ids=pair.Key.Split(':');if(ids.Length!=2)continue;
                    var graph=L(Get(project,"graphs")).Select(D).FirstOrDefault(g=>S(g,"id")==ids[0]);if(graph==null)continue;
                    var node=L(Get(graph,"nodes")).Select(D).FirstOrDefault(n=>S(n,"id")==ids[1]);if(node==null)continue;
                    nodes.Items.Add(new ComboBoxItem{Content="L"+Num(D(pair.Value),"start")+"   "+S(node,"type")+"   ·   "+ids[1],Tag=pair.Key});
                }
                if(nodes.Items.Count>0){
                    nodes.SelectedIndex=0;links.Children.Add(nodes);
                    links.Children.Add(B("Find code",()=>{
                        var location=D(map[(string)((ComboBoxItem)nodes.SelectedItem).Tag]);
                        mainFile.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                        int lineIndex=(int)Num(location,"start")-1;
                        source.UpdateLayout();
                        if(lineIndex<0||lineIndex>=source.LineCount)return;
                        source.Select(source.GetCharacterIndexFromLineIndex(lineIndex),source.GetLineLength(lineIndex));
                        source.ScrollToLine(lineIndex);source.Focus();
                    }));
                    links.Children.Add(B("Go to node",()=>{
                        var ids=((string)((ComboBoxItem)nodes.SelectedItem).Tag).Split(':');
                        detailed=true;GoTo(ids[0],ids[1]);
                    }));
                    page.Children.Add(links);
                }
            }
            page.Children.Add(source);
        }catch(Exception e){page.Children.Add(T(e.Message,14,accent));page.Children.Add(B("Go to Graph",()=>Show("Graph")));}
    }
}
}
