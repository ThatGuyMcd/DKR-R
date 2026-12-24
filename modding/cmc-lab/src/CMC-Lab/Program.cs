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
public class LabWindow: Window {
    readonly SolidColorBrush bg=Brush("#0B1F2E"), shell=Brush("#081B28"), panel=Brush("#102C3C"), line=Brush("#315164"), cream=Brush("#FFF2C7"), accent=Brush("#FFC76C"), muted=Brush("#A3BECB"), text=Brush("#E7F0F4");
    static SolidColorBrush Brush(string s) { return (SolidColorBrush)new BrushConverter().ConvertFromString(s); }
    readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=16*1024*1024,RecursionLimit=100};
    readonly string root; readonly string python; readonly string work;
    Obj project, catalog; Dictionary<string,Obj> defs=new Dictionary<string,Obj>();
    string currentFile, screen="Home", selected, pendingNode,pendingPin, graphId="main", lastReceipt, buildSnapshot; bool busy,dirty,includeSourceMap; double zoom=1;
    readonly Stack<string> undo=new Stack<string>(),redo=new Stack<string>();
    Grid body; TextBlock crumb,status; Canvas canvas; StackPanel inspector,palette; ScrollViewer graphScroll; Border pendingButton; readonly Dictionary<string,Point> pins=new Dictionary<string,Point>();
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
        root=LocateRoot();string bundled=IO.Combine(root,"tools","python","python.exe");if(Directory.Exists(IO.Combine(root,"tools"))&&!File.Exists(bundled))throw new FileNotFoundException("Bundled Python is missing.");python=File.Exists(bundled)?bundled:(Environment.GetEnvironmentVariable("CMC_LAB_PYTHON")??"py");work=IO.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"CMC Lab");Directory.CreateDirectory(work);
        Title="CMC Lab — Custom Magic Code Lab";Width=1520;Height=960;MinWidth=1000;MinHeight=680;Background=bg;Foreground=text;FontFamily=new FontFamily("Segoe UI");FontSize=13;
        try{catalog=Engine("catalog");foreach(var n in L(Get(catalog,"nodes")).Select(D))defs[S(n,"id")]=n;project=Engine("new","starting-bananas");}
        catch(Exception e){if(smoke||File.Exists(bundled))throw;catalog=O("nodes",new List<object>(),"templates",new List<object>());project=O("metadata",O("name","Engine unavailable"),"graphs",new List<object>());MessageBox.Show("Python 3.11+ and the included CMC Lab engine are required. "+e.Message);}
        BuildShell();Show("Home");var recovery=IO.Combine(work,"recovery.cmclab");if(!smoke&&File.Exists(recovery)&&MessageBox.Show(this,"Restore your last autosaved project?","Recovery",MessageBoxButton.YesNo)==MessageBoxResult.Yes){try{project=Parse(File.ReadAllText(recovery));dirty=true;Show("Graph");}catch(Exception ex){SetStatus(ex.Message);}}var timer=new System.Windows.Threading.DispatcherTimer{Interval=TimeSpan.FromSeconds(30)};timer.Tick+=(sender,args)=>{if(dirty&&!busy){try{Atomic(recovery,Serialize(project));}catch(Exception ex){SetStatus("Recovery: "+ex.Message);}}};if(!smoke)timer.Start();
        Closing+=(s,e)=>{if(busy){e.Cancel=true;MessageBox.Show(this,"A task is running. Wait for it to finish.");}else if(dirty&&MessageBox.Show(this,"Close without saving current changes?","CMC Lab",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)e.Cancel=true;};
        PreviewKeyDown+=(s,e)=>{if(Keyboard.Modifiers==ModifierKeys.Control){if(e.Key==Key.S){Safe(Save);e.Handled=true;}if(e.Key==Key.Z){Undo();e.Handled=true;}if(e.Key==Key.Y){Redo();e.Handled=true;}}};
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
        File.WriteAllText(report,"PASS: native WPF construction, 7 screens, 70 nodes, 6 starter nodes and 6 wires, bundled toolchain.");
    }
    TextBlock T(string s,double size=13,Brush clr=null,bool bold=false){return new TextBlock{Text=s,FontSize=size,Foreground=clr??text,FontWeight=bold?FontWeights.SemiBold:FontWeights.Normal,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,3,0,3)};}
    Button B(string s,Action click,bool gold=false){var b=new Button{Content=s,Padding=new Thickness(13,8,13,8),Margin=new Thickness(3),Background=gold?accent:panel,Foreground=gold?shell:text,BorderBrush=gold?accent:line,BorderThickness=new Thickness(1),Cursor=Cursors.Hand};b.Click+=(o,e)=>Safe(click);return b;}
    TextBox Box(string s,Action<string> changed=null,bool multi=false){var b=new TextBox{Text=s,Foreground=text,Background=shell,BorderBrush=line,Padding=new Thickness(8),Margin=new Thickness(0,3,0,8),AcceptsReturn=multi,VerticalScrollBarVisibility=multi?ScrollBarVisibility.Auto:ScrollBarVisibility.Disabled,TextWrapping=multi?TextWrapping.Wrap:TextWrapping.NoWrap};if(changed!=null)b.LostFocus+=(o,e)=>Safe(()=>changed(b.Text));return b;}
    StackPanel Column(double width=Double.NaN){var p=new StackPanel{Margin=new Thickness(12)};if(!Double.IsNaN(width))p.Width=width;return p;}
    StackPanel Row(){return new StackPanel{Orientation=Orientation.Horizontal};}
    ScrollViewer Scroll(UIElement ui){return new ScrollViewer{Content=ui,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};}
    Border Panel(UIElement ui){return new Border{Child=ui,BorderBrush=line,BorderThickness=new Thickness(1),Background=panel,CornerRadius=new CornerRadius(7),Margin=new Thickness(6)};}
    void SetStatus(string s){if(status!=null)status.Text=s;}
    void BuildShell(){
        var dock=new DockPanel();Content=dock;
        var header=new DockPanel{Background=shell,Height=65,LastChildFill=true};
        var brand=T("CMC LAB",28,cream,true);brand.FontStyle=FontStyles.Italic;brand.Margin=new Thickness(18,12,24,0);DockPanel.SetDock(brand,Dock.Left);header.Children.Add(brand);
        var buttons=Row();foreach(var s in new[]{"Home","Graph","Settings","Tools UI","Library","Build","Expert"}){string tab=s;buttons.Children.Add(B(tab,()=>Show(tab)));}
        DockPanel.SetDock(buttons,Dock.Left);header.Children.Add(buttons);
        var actions=Row();actions.Children.Add(B("Save",Save));actions.Children.Add(B("Build .NRM",()=>{Show("Build");StartBuild();},true));DockPanel.SetDock(actions,Dock.Right);header.Children.Add(actions);
        DockPanel.SetDock(header,Dock.Top);dock.Children.Add(header);
        var stripe=new Rectangle{Height=4,Fill=accent};DockPanel.SetDock(stripe,Dock.Top);dock.Children.Add(stripe);
        var sub=new DockPanel{Background=panel,Height=46};crumb=T("",17,cream,true);crumb.Margin=new Thickness(15,8,5,5);sub.Children.Add(crumb);
        var r=Row();r.Children.Add(B("Undo",Undo));r.Children.Add(B("Redo",Redo));r.Children.Add(B("Open",Open));r.Children.Add(B("Save As",()=>SaveAs()));DockPanel.SetDock(r,Dock.Right);sub.Children.Insert(0,r);DockPanel.SetDock(sub,Dock.Top);dock.Children.Add(sub);
        status=T("SDK 2.1 · Offline-first · Runtime unqualified",12,muted);status.Margin=new Thickness(12,4,12,4);DockPanel.SetDock(status,Dock.Bottom);dock.Children.Add(status);
        body=new Grid();dock.Children.Add(body);
    }
    void Show(string s){screen=s;body.Children.Clear();crumb.Text=S(Meta,"name","Untitled")+"  /  "+s+(dirty?" *":"");if(s=="Home")Home();else if(s=="Graph")GraphView();else if(s=="Settings")Settings();else if(s=="Tools UI")Tools();else if(s=="Library")Library();else if(s=="Build")BuildView();else Expert();}
    void Mark(){undo.Push(Serialize(project));if(undo.Count>100){var a=undo.Take(100).Reverse().ToArray();undo.Clear();foreach(var v in a)undo.Push(v);}redo.Clear();dirty=true;crumb.Text=S(Meta,"name")+" / "+screen+" *";}
    void Undo(){if(undo.Count==0)return;redo.Push(Serialize(project));project=Parse(undo.Pop());dirty=true;selected=null;Show(screen);}
    void Redo(){if(redo.Count==0)return;undo.Push(Serialize(project));project=Parse(redo.Pop());dirty=true;selected=null;Show(screen);}
    void ReplaceProject(Obj p){project=p;currentFile=null;selected=null;pendingNode=null;graphId="main";undo.Clear();redo.Clear();dirty=false;lastReceipt=null;Show("Graph");}
    bool CanReplace(){return !dirty||MessageBox.Show(this,"Discard unsaved changes?","CMC Lab",MessageBoxButton.YesNo)==MessageBoxResult.Yes;}
    void New(string template){if(CanReplace())ReplaceProject(Engine("new",template));}
    void Save(){if(currentFile==null){SaveAs();return;}Atomic(currentFile,Serialize(project));dirty=false;crumb.Text=S(Meta,"name")+" / "+screen;SetStatus("Saved "+currentFile);}
    void SaveAs(){var d=new SaveFileDialog{Filter="CMC Lab project (*.cmclab)|*.cmclab",DefaultExt=".cmclab",FileName=S(Meta,"id","mod")+".cmclab"};if(d.ShowDialog()==true){currentFile=d.FileName;Save();}}
    static void Atomic(string file,string value){string tmp=file+".tmp-"+Guid.NewGuid().ToString("N");File.WriteAllText(tmp,value,new UTF8Encoding(false));try{if(File.Exists(file))File.Replace(tmp,file,file+".bak",true);else File.Move(tmp,file);}finally{if(File.Exists(tmp))File.Delete(tmp);}}
    void Open(){if(!CanReplace())return;var d=new OpenFileDialog{Filter="CMC Lab (*.cmclab)|*.cmclab"};if(d.ShowDialog()==true){if(new FileInfo(d.FileName).Length>8*1024*1024)throw new Exception("Project too large.");var p=Parse(File.ReadAllText(d.FileName));if(S(p,"format")!="cmclab"||Num(p,"formatVersion")!=1)throw new Exception("Unsupported project.");ReplaceProject(p);currentFile=d.FileName;Show("Graph");}}
    string Snapshot(){string dir=currentFile==null?work:IO.GetDirectoryName(currentFile);var path=IO.Combine(dir,".cmclab-snapshot-"+Guid.NewGuid().ToString("N")+".cmclab");File.WriteAllText(path,Serialize(project),new UTF8Encoding(false));return path;}
    Obj WithSnapshot(string command,params string[] args){string f=Snapshot();try{return Engine(new[]{command,f}.Concat(args).ToArray());}finally{File.Delete(f);}}
    void Home(){
        var page=Column();body.Children.Add(Scroll(page));var hero=Column();hero.Children.Add(T("CUSTOM MAGIC CODE LAB",13,muted,true));hero.Children.Add(T("BUILD YOUR OWN RACE RULES.",43,cream,true));hero.Children.Add(T("Create configurable Custom Magic Codes with visual scripting, from your first node to a real .NRM.",16,muted));var r=Row();r.Children.Add(B("+ New project",()=>New("blank"),true));r.Children.Add(B("Open project",Open));r.Children.Add(B("Open example graph",()=>New("starting-bananas")));hero.Children.Add(r);page.Children.Add(Panel(hero));
        page.Children.Add(T("Create",24,cream,true));var row=Row();foreach(var t in new[]{"Graph","Settings","Tools UI","Library","Expert"}){string v=t;row.Children.Add(B(v,()=>Show(v)));}page.Children.Add(row);page.Children.Add(T("Starter projects",22,cream,true));TemplateRows(page);
        page.Children.Add(B("Check SDK and compiler",()=>{Show("Build");}));
        page.Children.Add(T("Toolkit requires trusted pinned Clang, LLD and RecompModTool. The application never enables guest mods automatically.",13,muted));
    }
    void TemplateRows(StackPanel page){foreach(var t in L(Get(catalog,"templates")).Select(D)){var c=Column();c.Children.Add(T(S(t,"name"),19,cream,true));c.Children.Add(T(S(t,"description"),13,muted));string id=S(t,"id");c.Children.Add(B(S(t,"mode")=="source"?"Open SDK source":"Create graph",()=>New(id)));page.Children.Add(Panel(c));}}
    void Library(){var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Node & Template Library",30,cream,true));page.Children.Add(T("Starter projects and unmodified SDK example source.",14,muted));TemplateRows(page);foreach(var grp in defs.Values.GroupBy(x=>S(x,"category"))){page.Children.Add(T(grp.Key,20,cream,true));foreach(var d in grp){page.Children.Add(T(S(d,"name")+" — "+S(d,"help"),13,muted));}}}
    void GraphView(){
        if(S(project,"mode")=="source"){var c=Column();body.Children.Add(c);c.Children.Add(T("Source-first SDK example",24,cream,true));c.Children.Add(T("This SDK example is not an editable graph. Inspect it in Expert or build explicitly.",14,muted));c.Children.Add(B("Expert Source",()=>Show("Expert")));return;}
        var grid=new Grid();grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(235)});grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(1,GridUnitType.Star)});grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(315)});body.Children.Add(grid);
        var left=Column();left.Children.Add(T("PROJECT EXPLORER",13,cream,true));foreach(var g in L(Get(project,"graphs")).Select(D)){string id=S(g,"id");left.Children.Add(B(S(g,"name"),()=>{graphId=id;selected=null;Show("Graph");}));}left.Children.Add(B("+ Graph",()=>{Mark();var id=Guid.NewGuid().ToString("N");L(project["graphs"]).Add(O("id",id,"name","Graph "+(L(project["graphs"]).Count+1),"nodes",new List<object>(),"edges",new List<object>()));graphId=id;Show("Graph");}));left.Children.Add(T("NODE LIBRARY",13,cream,true));var search=Box("");left.Children.Add(search);palette=Column();left.Children.Add(palette);search.TextChanged+=(o,e)=>FillPalette(search.Text);FillPalette("");Grid.SetColumn(left,0);var scroll=Scroll(left);Grid.SetColumn(scroll,0);grid.Children.Add(scroll);
        var middle=new DockPanel();Grid.SetColumn(middle,1);grid.Children.Add(middle);var toolbar=Row();toolbar.Children.Add(B("Validate",ValidateGraph));toolbar.Children.Add(B("Delete node",DeleteNode));toolbar.Children.Add(B("Clear connection",()=>{pendingNode=null;pendingPin=null;SetStatus("Connection cancelled");}));toolbar.Children.Add(B("Zoom −",()=>SetZoom(Math.Max(.4,zoom-.1))));toolbar.Children.Add(B("Zoom +",()=>SetZoom(Math.Min(2,zoom+.1))));DockPanel.SetDock(toolbar,Dock.Top);middle.Children.Add(toolbar);
        canvas=new Canvas{Width=2600,Height=2000,Background=Brush("#091D29"),ClipToBounds=false};graphScroll=new ScrollViewer{Content=canvas,HorizontalScrollBarVisibility=ScrollBarVisibility.Auto,VerticalScrollBarVisibility=ScrollBarVisibility.Auto};middle.Children.Add(graphScroll);
        inspector=Column();var right=Scroll(inspector);Grid.SetColumn(right,2);grid.Children.Add(right);SetZoom(zoom);DrawGraph();Properties();
        canvas.MouseDown+=(o,e)=>{if(e.OriginalSource==canvas){selected=null;Properties();}};
    }
    void FillPalette(string search){palette.Children.Clear();foreach(var group in defs.Values.Where(d=>(S(d,"name")+" "+S(d,"category")).IndexOf(search,StringComparison.OrdinalIgnoreCase)>=0).GroupBy(d=>S(d,"category"))){palette.Children.Add(T(group.Key,13,accent,true));foreach(var d in group){string id=S(d,"id");var b=B(S(d,"name"),()=>AddNode(id));b.ToolTip=S(d,"help");palette.Children.Add(b);}}}
    void AddNode(string type){Mark();var d=defs[type];var pars=D(Get(d,"params")).ToDictionary(a=>a.Key,a=>Get(D(a.Value),"default"));var id=Guid.NewGuid().ToString("N");double x=graphScroll.HorizontalOffset/zoom+50+(Nodes.Count%3)*45,y=graphScroll.VerticalOffset/zoom+80+(Nodes.Count%4)*40;Nodes.Add(O("id",id,"type",type,"version",1,"x",x,"y",y,"params",pars,"literals",new Obj()));selected=id;DrawGraph();Properties();}
    void SetZoom(double z){zoom=z;if(canvas!=null)canvas.LayoutTransform=new ScaleTransform(z,z);}
    Brush PinColor(string type){return type=="exec"?cream:type=="bool"?Brush("#FF8584"):type=="text"?Brush("#C2A7EF"):type=="racer"||type=="handle"?Brush("#74B4EE"):Brush("#67D6B5");}
    Brush HeaderColor(string kind){return kind=="event"?Brush("#913F34"):kind=="value"?Brush("#246653"):kind=="flow"?Brush("#946037"):Brush("#285C80");}
    void DrawGraph(){
        if(canvas==null)return;canvas.Children.Clear();pins.Clear();nodeViews.Clear();wires.Clear();
        for(int x=20;x<2600;x+=36){var l=new Line{X1=x,X2=x,Y1=0,Y2=2000,Stroke=Brush("#122F40"),StrokeThickness=.5,IsHitTestVisible=false};canvas.Children.Add(l);}
        for(int y=20;y<2000;y+=36){var l=new Line{X1=0,X2=2600,Y1=y,Y2=y,Stroke=Brush("#122F40"),StrokeThickness=.5,IsHitTestVisible=false};canvas.Children.Add(l);}
        foreach(var n in Nodes.Select(D)){
            string id=S(n,"id"),typ=S(n,"type");Obj d;if(!defs.TryGetValue(typ,out d))continue;
            double x=Num(n,"x"),y=Num(n,"y");var ins=D(Get(d,"inputs"));var outs=D(Get(d,"outputs"));int count=Math.Max(ins.Count,outs.Count);double h=42+count*30;var box=new Border{Background=panel,BorderBrush=id==selected?accent:line,BorderThickness=new Thickness(id==selected?2:1),CornerRadius=new CornerRadius(7),Width=210,Height=h,Padding=new Thickness(0)};var stack=new StackPanel();box.Child=stack;var title=new Border{Height=36,Background=HeaderColor(S(d,"kind")),Child=T(S(d,"name"),14,cream,true),Padding=new Thickness(9,4,4,3),Cursor=Cursors.SizeAll};stack.Children.Add(title);Point start=new Point();double sx=0,sy=0;bool dragging=false;
            title.MouseLeftButtonDown+=(o,e)=>{selected=id;Properties();start=e.GetPosition(canvas);sx=Num(n,"x");sy=Num(n,"y");dragging=true;Mark();title.CaptureMouse();e.Handled=true;};
            title.MouseMove+=(o,e)=>{if(!dragging)return;var at=e.GetPosition(canvas);n["x"]=Math.Max(0,sx+at.X-start.X);n["y"]=Math.Max(0,sy+at.Y-start.Y);Canvas.SetLeft(box,Num(n,"x"));Canvas.SetTop(box,Num(n,"y"));UpdatePins(n,d);DrawWires();};
            title.MouseLeftButtonUp+=(o,e)=>{if(dragging){dragging=false;title.ReleaseMouseCapture();DrawGraph();}};
            box.MouseRightButtonDown+=(o,e)=>{selected=id;Properties();};var a=ins.ToList();var b=outs.ToList();
            for(int i=0;i<count;i++){
                var row=new Grid{Height=30};row.ColumnDefinitions.Add(new ColumnDefinition());row.ColumnDefinitions.Add(new ColumnDefinition());
                if(i<a.Count){string pin=a[i].Key,pt=Convert.ToString(a[i].Value);var p=new Button{Content="● "+pin,Foreground=PinColor(pt),Background=panel,BorderThickness=new Thickness(0),HorizontalContentAlignment=HorizontalAlignment.Left,Padding=new Thickness(3),ToolTip=pt};p.Click+=(o,e)=>Safe(()=>Connect(id,pin));row.Children.Add(p);}
                if(i<b.Count){string pin=b[i].Key,pt=Convert.ToString(b[i].Value);var p=new Button{Content=pin+" ●",Foreground=PinColor(pt),Background=panel,BorderThickness=new Thickness(0),HorizontalContentAlignment=HorizontalAlignment.Right,Padding=new Thickness(3),ToolTip=pt};p.Click+=(o,e)=>{pendingNode=id;pendingPin=pin;selected=id;Properties();SetStatus("Connect "+S(d,"name")+"."+pin+" to an input");};Grid.SetColumn(p,1);row.Children.Add(p);}
                stack.Children.Add(row);
            }
            Canvas.SetLeft(box,x);Canvas.SetTop(box,y);System.Windows.Controls.Panel.SetZIndex(box,2);canvas.Children.Add(box);nodeViews[id]=box;UpdatePins(n,d);
        }
        DrawWires();
    }
    void UpdatePins(Obj n,Obj d){string id=S(n,"id");double x=Num(n,"x"),y=Num(n,"y");int i=0;foreach(var k in D(Get(d,"inputs")).Keys)pins[id+"/in/"+k]=new Point(x,y+36+15+30*i++);i=0;foreach(var k in D(Get(d,"outputs")).Keys)pins[id+"/out/"+k]=new Point(x+210,y+36+15+30*i++);}
    void DrawWires(){foreach(var w in wires)canvas.Children.Remove(w);wires.Clear();foreach(var e in Edges.Select(D)){Point a,b;if(!pins.TryGetValue(S(e,"from")+"/out/"+S(e,"out"),out a)||!pins.TryGetValue(S(e,"to")+"/in/"+S(e,"in"),out b))continue;double d=Math.Max(45,Math.Abs(b.X-a.X)*.5);var g=new PathGeometry();var fig=new PathFigure{StartPoint=a};fig.Segments.Add(new BezierSegment(new Point(a.X+d,a.Y),new Point(b.X-d,b.Y),b,true));g.Figures.Add(fig);var n=Nodes.Select(D).FirstOrDefault(v=>S(v,"id")==S(e,"from"));var spec=defs[S(n,"type")];var path=new System.Windows.Shapes.Path{Data=g,Stroke=PinColor(S(D(Get(spec,"outputs")),S(e,"out"))),StrokeThickness=3};System.Windows.Controls.Panel.SetZIndex(path,1);path.MouseRightButtonUp+=(o,event_)=>{Mark();Edges.Remove(e);DrawWires();Properties();event_.Handled=true;};canvas.Children.Add(path);wires.Add(path);}}
    void Connect(string id,string pin){if(pendingNode==null)return;var a=Nodes.Select(D).First(n=>S(n,"id")==pendingNode);var b=Nodes.Select(D).First(n=>S(n,"id")==id);string t=S(D(Get(defs[S(a,"type")],"outputs")),pendingPin),u=S(D(Get(defs[S(b,"type")],"inputs")),pin);if(t!=u||id==pendingNode)throw new Exception("Incompatible connection "+t+" → "+u);Mark();Edges.RemoveAll(e=>S(D(e),"to")==id&&S(D(e),"in")==pin||t=="exec"&&S(D(e),"from")==pendingNode&&S(D(e),"out")==pendingPin);Edges.Add(O("from",pendingNode,"out",pendingPin,"to",id,"in",pin));pendingNode=null;pendingPin=null;DrawWires();Properties();}
    void DeleteNode(){if(selected==null)return;Mark();Nodes.RemoveAll(n=>S(D(n),"id")==selected);Edges.RemoveAll(e=>S(D(e),"from")==selected||S(D(e),"to")==selected);selected=null;pendingNode=null;DrawGraph();Properties();}
    void Field(StackPanel c,string label,string value,Action<string> set){c.Children.Add(T(label,12,muted));c.Children.Add(Box(value,set));}
    void Choice(StackPanel c,string label,IEnumerable<string> choices,string current,Action<string> change){c.Children.Add(T(label,12,muted));var combo=new ComboBox{ItemsSource=choices.ToList(),SelectedItem=current,Margin=new Thickness(0,3,0,8),Padding=new Thickness(5)};combo.SelectionChanged+=(o,e)=>{if(combo.SelectedItem!=null)Safe(()=>change(combo.SelectedItem.ToString()));};c.Children.Add(combo);}
    object Value(string s,string typ){if(typ=="number"){double v;if(!Double.TryParse(s,NumberStyles.Float,CultureInfo.InvariantCulture,out v)||Double.IsNaN(v)||Double.IsInfinity(v))throw new Exception("Enter a finite number");return v;}if(typ=="int"){int v;if(!Int32.TryParse(s,out v))throw new Exception("Enter an integer");return v;}if(typ=="bool"){bool v;if(!Boolean.TryParse(s,out v))throw new Exception("Enter true or false");return v;}return s;}
    void Properties(){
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
    void ValidateGraph(){var r=WithSnapshot("validate");var issues=L(Get(r,"issues")).Select(D).ToList();SetStatus(issues.Count(x=>S(x,"severity")=="error")+" errors · "+issues.Count(x=>S(x,"severity")=="warning")+" warnings");MessageBox.Show(this,String.Join("\n",issues.Select(x=>S(x,"severity")+": "+S(x,"message"))),"Graph validation");}
    void Settings(){
        var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Settings Designer",30,cream,true));page.Children.Add(T("Project identity and options exposed to DKR-R players.",14,muted));if(S(project,"mode")=="source"){page.Children.Add(T("Source-first example retains its original SDK manifest. Open Expert to inspect or export.",14,accent));return;}var md=Meta;
        foreach(var k in new[]{"name","id","version","description","minimumVersion"}){string key=k;Field(page,key,S(md,key),v=>{if(S(md,key)!=v){Mark();md[key]=v;}});}
        Field(page,"Author",String.Join(", ",L(Get(md,"authors"))),v=>{Mark();md["authors"]=v.Split(',').Select(x=>(object)x.Trim()).ToList();});
        Choice(page,"Profile",new[]{"compact","standard","large"},S(Target,"profile"),v=>{Mark();Target["profile"]=v;});
        Choice(page,"Development session",new[]{"false","true"},Bool(Target,"development")?"true":"false",v=>{Mark();Target["development"]=v=="true";});
        Choice(page,"Target ROM revisions",new[]{"Both US revisions","US v1.0 only","US v1.1 only"},L(Get(Target,"revisions")).Count==2?"Both US revisions":L(Get(Target,"revisions")).Contains("us.v77")?"US v1.0 only":"US v1.1 only",v=>{Mark();Target["revisions"]=v=="Both US revisions"?new List<object>{"us.v77","us.v80"}:new List<object>{v=="US v1.0 only"?"us.v77":"us.v80"};});
        Field(page,"Dependencies (comma separated)",String.Join(", ",L(Get(project,"dependencies"))),v=>{Mark();project["dependencies"]=v.Split(new[]{char.Parse(",")},StringSplitOptions.RemoveEmptyEntries).Select(x=>(object)x.Trim()).ToList();});
        page.Children.Add(T("Mod options",22,cream,true));var r=Row();foreach(var kind in new[]{"number","enum","string"}){string k=kind;r.Children.Add(B("+ "+kind,()=>{Mark();var s=O("id","option_"+Guid.NewGuid().ToString("N").Substring(0,6),"name","New option","kind",k,"live",false);if(k=="number"){s["min"]=0;s["max"]=10;s["default"]=5;}else if(k=="enum"){s["options"]=new List<object>{"Off","On"};s["default"]="Off";}else s["default"]="";L(project["settings"]).Add(s);Show("Settings");}));}page.Children.Add(r);
        foreach(var s in L(Get(project,"settings")).Select(D)){var p=Column();p.Children.Add(T(S(s,"name"),20,cream,true));foreach(var k in new[]{"id","name","default","min","max"}.Where(s.ContainsKey)){string key=k;Field(p,key,S(s,key),v=>{object val=S(s,"kind")=="number"&&(key=="default"||key=="min"||key=="max")?Value(v,"number"):v;if(!Object.Equals(Get(s,key),val)){Mark();s[key]=val;}});}
            if(S(s,"kind")=="enum")Field(p,"Enum choices (| separated)",String.Join("|",L(Get(s,"options"))),v=>{Mark();s["options"]=v.Split('|').Select(x=>(object)x.Trim()).ToList();});
            if(S(s,"kind")!="string")Choice(p,"Allow live changes",new[]{"false","true"},Bool(s,"live")?"true":"false",v=>{Mark();s["live"]=v=="true";});
            p.Children.Add(B("Remove option",()=>{Mark();L(project["settings"]).Remove(s);Show("Settings");}));page.Children.Add(Panel(p));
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
            foreach(var typ in new[]{"text","button","number","integer","toggle","enum","search","vector","colour"}){string kind=typ;row.Children.Add(B("+ "+kind,()=>{Mark();var f=O("id","field_"+Guid.NewGuid().ToString("N").Substring(0,6),"type",kind,"label","New "+kind);if(kind=="button")f["action"]=1;if(kind=="number"||kind=="integer"){f["min"]=0;f["max"]=10;f["default"]=5;f["argument"]=2;}if(kind=="vector"||kind=="colour"||kind=="toggle"||kind=="search")f["argument"]=2;if(kind=="enum"){f["choices"]=new List<object>{"Off","On"};f["default"]=0;f["argument"]=2;}L(p["fields"]).Add(f);Show("Tools UI");}));}area.Children.Add(row);
            foreach(var f in L(Get(p,"fields")).Select(D)){var field=Column();field.Children.Add(T(S(f,"label")+" · "+S(f,"type"),18,cream,true));foreach(var k in new[]{"id","label","action","argument","min","max","default"}.Where(f.ContainsKey)){string key=k;Field(field,key,S(f,key),v=>{Mark();f[key]=key=="id"||key=="label"?v:Value(v,S(f,"type")=="number"&&(key=="min"||key=="max"||key=="default")?"number":"int");});}if(f.ContainsKey("choices"))Field(field,"Choices (| separated)",String.Join("|",L(f["choices"])),v=>{Mark();f["choices"]=v.Split('|').Select(x=>(object)x).ToList();});field.Children.Add(B("Remove field",()=>{Mark();L(p["fields"]).Remove(f);Show("Tools UI");}));area.Children.Add(Panel(field));}
            area.Children.Add(B("Remove page",()=>{Mark();pages.Remove(p);Show("Tools UI");}));page.Children.Add(Panel(area));}
    }
    void BuildView(){var page=Column();body.Children.Add(Scroll(page));page.Children.Add(T("Build & Export",30,cream,true));page.Children.Add(T("Validate → Generate C → SDK compile/link/package → Inspect",16,muted));var r=Row();r.Children.Add(B("Build .NRM",StartBuild,true));r.Children.Add(B("Validate",ValidateGraph));r.Children.Add(B("Export source ZIP",ExportSource));r.Children.Add(B("Export inspected NRM",ExportNrm));page.Children.Add(r);
        var sourceMap=new CheckBox{Content="Include diagnostic source map",IsChecked=includeSourceMap,Foreground=text,Margin=new Thickness(5,5,0,8),ToolTip="Adds callback source locations for debugging; uses bundled LLVM helpers."};sourceMap.Checked+=(o,e)=>includeSourceMap=true;sourceMap.Unchecked+=(o,e)=>includeSourceMap=false;page.Children.Add(sourceMap);
        page.Children.Add(T("SDK toolchain",20,cream,true));Obj dr;try{dr=Engine("doctor");}catch(Exception e){dr=O("errors",new List<object>{e.Message});}
        var conf=D(Get(dr,"tools"));foreach(var k in new[]{"clang","lld","modtool"})page.Children.Add(T(k+" · "+S(D(Get(conf,k)),"path",S(D(Get(conf,k)),"error","Unconfigured")),13,Bool(D(Get(conf,k)),"verified")?Brush("#67D6B5"):accent));
        page.Children.Add(T(Bool(dr,"ready")?"Toolchain ready":"Toolchain unavailable",14,Bool(dr,"ready")?Brush("#67D6B5"):accent,true));foreach(var issue in L(Get(dr,"errors")))page.Children.Add(T(Convert.ToString(issue),13,accent));if(S(dr,"source")=="bundled")page.Children.Add(T("Included tools: no separate setup needed.",13,muted));else page.Children.Add(B("Select trusted Clang, LLD and RecompModTool",PinToolchain));page.Children.Add(T("Build results",22,cream,true));if(lastReceipt!=null&&File.Exists(lastReceipt)){var receipt=Parse(File.ReadAllText(lastReceipt));page.Children.Add(T(S(receipt,"status"),20,S(receipt,"status")=="inspected"?Brush("#67D6B5"):accent,true));foreach(var v in L(Get(receipt,"stages")).Select(D))page.Children.Add(T(S(v,"stage")+": "+S(v,"message"),13,muted));var log=Box(S(receipt,"log"),null,true);log.IsReadOnly=true;log.MinHeight=150;page.Children.Add(log);page.Children.Add(B("Open build folder",()=>Process.Start(new ProcessStartInfo(S(receipt,"path")){UseShellExecute=true})));}else page.Children.Add(T("No build yet. Actual SDK tools are required.",14,muted));page.Children.Add(B("Launch DKR-R for manual testing",LaunchGame));
    }
    string ChooseExe(string label){var d=new OpenFileDialog{Title=label,Filter="Executables (*.exe)|*.exe|All files|*.*"};return d.ShowDialog()==true?d.FileName:null;}
    void PinToolchain(){var a=ChooseExe("Select trusted Clang executable");if(a==null)return;var b=ChooseExe("Select trusted LLD executable");if(b==null)return;var c=ChooseExe("Select matching RecompModTool executable");if(c==null)return;if(MessageBox.Show(this,"Pin these exact trusted files for future builds?","Toolchain",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;Engine("pin",a,b,c);Show("Build");}
    async void StartBuild(){
        if(busy)return;if(MessageBox.Show(this,"Compile this project with the pinned SDK toolchain? Guest code will not be executed.","Build",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;
        string f=Snapshot();buildSnapshot=Serialize(project);string output=IO.Combine(work,"builds");bool map=includeSourceMap;await RunAsync(()=>map?Engine("build",f,output,"--source-map"):Engine("build",f,output),r=>{lastReceipt=IO.Combine(S(r,"path"),"receipt.json");Show("Build");SetStatus(S(r,"status")+" — "+S(r,"error","Package inspected; runtime still pending"));});File.Delete(f);
    }
    void ExportSource(){var d=new SaveFileDialog{Filter="ZIP source (*.zip)|*.zip",FileName=S(Meta,"id","mod")+"-source.zip",OverwritePrompt=true};if(d.ShowDialog()==true){if(File.Exists(d.FileName))throw new Exception("Choose a new filename.");WithSnapshot("export-source",d.FileName);SetStatus("Source ZIP exported: "+d.FileName);}}
    void ExportNrm(){if(lastReceipt==null)throw new Exception("Build and inspect a package first.");var r=Parse(File.ReadAllText(lastReceipt));if(S(r,"status")!="inspected")throw new Exception("Last build is not inspected.");if(buildSnapshot!=Serialize(project)&&MessageBox.Show(this,"Project changed. Export the selected older inspected build?","Export",MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;var d=new SaveFileDialog{Filter="NRM (*.nrm)|*.nrm",FileName=IO.GetFileName(S(D(Get(r,"package")),"path"))};if(d.ShowDialog()==true){Engine("export-package",lastReceipt,d.FileName);SetStatus("Exported inspected NRM");}}
    void LaunchGame(){var path=ChooseExe("Select your compatible DKR-R executable");if(path!=null&&MessageBox.Show(this,"Launch DKR-R? Import and approve the exported .NRM manually in MODS / HACKS.","Manual testing",MessageBoxButton.YesNo)==MessageBoxResult.Yes)Process.Start(new ProcessStartInfo(path){UseShellExecute=true,WorkingDirectory=IO.GetDirectoryName(path)});}
    void Expert(){var page=Column();body.Children.Add(page);page.Children.Add(T("Expert Source",28,cream,true));page.Children.Add(T("Read-only generated C and metadata; source-first examples preserve original SDK files.",14,muted));try{var files=D(Get(WithSnapshot("preview"),"files"));var tabs=new ComboBox{ItemsSource=files.Keys,SelectedIndex=0,Margin=new Thickness(0,10,0,10)};page.Children.Add(tabs);var source=Box(S(files,Convert.ToString(tabs.SelectedItem)),null,true);source.FontFamily=new FontFamily("Consolas");source.IsReadOnly=true;source.Height=Math.Max(320,ActualHeight-300);source.HorizontalScrollBarVisibility=ScrollBarVisibility.Auto;source.TextWrapping=TextWrapping.NoWrap;tabs.SelectionChanged+=(o,e)=>source.Text=S(files,Convert.ToString(tabs.SelectedItem));page.Children.Add(source);page.Children.Add(B("Export source ZIP",ExportSource));}catch(Exception e){page.Children.Add(T(e.Message,14,accent));page.Children.Add(B("Go to Graph",()=>Show("Graph")));}}
}
}
