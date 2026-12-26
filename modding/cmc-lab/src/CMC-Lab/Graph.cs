using System;
using System.Linq;
using System.Windows;
using System.Windows.Input;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Shapes;
using Obj = System.Collections.Generic.Dictionary<string, object>;
using ShapePath = System.Windows.Shapes.Path;

namespace CmcLab {
public partial class LabWindow {
    TextBlock scaleText,checkText;
    Button repair,undoButton,redoButton;
    Grid stage;
    bool autofit=true;
    Obj Entry(string id){return D(Get(layout,id??""));}
    Obj Node(string id){return Nodes.Select(D).FirstOrDefault(n=>S(n,"id")==id);}
    bool Recipe {get{
        return Nodes.Count==6 && layout.All(pair=>S(Node(pair.Key)??new Obj(),"type")==S(D(pair.Value),"type"))
            && Edges.Select(D).All(e=>D(Get(Entry(S(e,"from")),"ports")).ContainsKey("out/"+S(e,"out"))
                && D(Get(Entry(S(e,"to")),"ports")).ContainsKey("in/"+S(e,"in")));
    }}
    bool Compact {get{return !detailed&&Recipe;}}
    void GraphWorkspace(){
        if(Compact&&Node(selected)==null)selected="value";
        var grid=new Grid();
        if(narrow){
            grid.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});grid.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});
            body.Children.Add(Scroll(grid));
        }else{
            grid.ColumnDefinitions.Add(new ColumnDefinition());
            grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(small?251:300)});body.Children.Add(grid);
        }
        var center=new DockPanel();
        var frame=Frame(center,Brush("#0A202E"),Brush("#235266"),14);
        if(narrow)frame.Height=Math.Max(428,Math.Min(640,(studio.ActualWidth>0?studio.ActualWidth:Width)*.68));
        grid.Children.Add(frame);
        var tools=new DockPanel{Margin=new Thickness(10,0,10,0)};
        var strip=Frame(tools,Brush("#113140"),line,0,0);strip.CornerRadius=new CornerRadius(14,14,0,0);strip.Height=49;
        DockIn(center,strip,Dock.Top);
        var controls=Row();controls.VerticalAlignment=VerticalAlignment.Center;
        undoButton=Flat("↶",Undo);redoButton=Flat("↷",Redo);undoButton.ToolTip="Undo";redoButton.ToolTip="Redo";
        undoButton.FontSize=21;redoButton.FontSize=21;
        controls.Children.Add(undoButton);controls.Children.Add(redoButton);
        controls.Children.Add(Flat("⛶  Fit",Fit));controls.Children.Add(Flat("−",()=>SetZoom(zoom/1.16)));
        scaleText=T("100%",12,muted);scaleText.VerticalAlignment=VerticalAlignment.Center;controls.Children.Add(scaleText);
        controls.Children.Add(Flat("+",()=>SetZoom(zoom*1.16)));
        var more=Flat("•••",OpenMenu);more.ToolTip="Editor tools, project settings and SDK";controls.Children.Add(more);
        DockIn(tools,controls,Dock.Right);
        var symbol=DrawIcon("M1,2 H6 V7 H1 Z M12,11 H17 V16 H12 Z M6,5 H9 Q14,5 14,11",muted);
        symbol.Margin=new Thickness(6,0,3,0);DockIn(tools,symbol,Dock.Left);
        var title=Flat(""+(S(Graph,"name")=="Main Graph"?"Main graph":S(Graph,"name")),NodePicker);
        title.ToolTip="Add nodes or switch graphs";title.Foreground=cream;title.FontSize=14;
        title.HorizontalContentAlignment=HorizontalAlignment.Left;DockIn(tools,title,Dock.Left);
        var size=T(Nodes.Count+" nodes / "+Edges.Count+" wires",12,muted);size.VerticalAlignment=VerticalAlignment.Center;
        size.TextWrapping=TextWrapping.NoWrap;size.TextTrimming=TextTrimming.CharacterEllipsis;size.Name="Connections";tools.Children.Add(size);
        var checkBar=new DockPanel{Margin=new Thickness(11,0,11,0)};
        var checks=Frame(checkBar,Brush("#113140"),line,0,0);checks.CornerRadius=new CornerRadius(0,0,14,14);checks.Height=60;
        DockIn(center,checks,Dock.Bottom);
        repair=B("",()=>{if(Compact)ToggleAmount();else NodePicker();});repair.VerticalAlignment=VerticalAlignment.Center;DockIn(checkBar,repair,Dock.Right);
        checkText=T("",13,teal,true);checkText.VerticalAlignment=VerticalAlignment.Center;checkText.Cursor=Cursors.Hand;
        checkText.MouseLeftButtonUp+=(s,e)=>ValidateGraph();checkText.ToolTip="Run SDK validation";checkBar.Children.Add(checkText);
        var legend=Row();legend.HorizontalAlignment=HorizontalAlignment.Center;legend.Height=38;
        foreach(var v in new[]{"▶  Flow","◆  Condition","●  Racer","●  Number"}){
            var label=T(v,12,v.Contains("Flow")?cream:v.Contains("Condition")?PinColor("bool"):v.Contains("Racer")?PinColor("racer"):gold);
            label.Margin=new Thickness(7,0,7,0);label.VerticalAlignment=VerticalAlignment.Center;legend.Children.Add(label);
        }
        DockIn(center,legend,Dock.Bottom);
        canvas=new Canvas{Background=Brushes.Transparent,HorizontalAlignment=HorizontalAlignment.Center,VerticalAlignment=VerticalAlignment.Center};
        graphScroll=new ScrollViewer{Content=canvas,HorizontalScrollBarVisibility=ScrollBarVisibility.Hidden,VerticalScrollBarVisibility=ScrollBarVisibility.Hidden,
            HorizontalContentAlignment=HorizontalAlignment.Center,VerticalContentAlignment=VerticalAlignment.Center};
        stage=new Grid{Background=Tiles(true),ClipToBounds=true};stage.Children.Add(graphScroll);center.Children.Add(stage);
        stage.SizeChanged+=(s,e)=>{if(s==stage&&autofit)Fit();};
        graphScroll.PreviewMouseWheel+=(s,e)=>{if(narrow&&Keyboard.Modifiers!=ModifierKeys.Control)return;SetZoom(zoom*(e.Delta>0?1.12:1/1.12));e.Handled=true;};
        Point origin=new Point();double ox=0,oy=0;
        graphScroll.MouseLeftButtonDown+=(s,e)=>{
            if(e.Handled)return;
            origin=e.GetPosition(stage);ox=graphScroll.HorizontalOffset;oy=graphScroll.VerticalOffset;
            graphScroll.CaptureMouse();CancelWire();
        };
        graphScroll.MouseMove+=(s,e)=>{if(graphScroll.IsMouseCaptured){
            var delta=e.GetPosition(stage)-origin;graphScroll.ScrollToHorizontalOffset(ox-delta.X);graphScroll.ScrollToVerticalOffset(oy-delta.Y);
        }};
        graphScroll.MouseLeftButtonUp+=(s,e)=>graphScroll.ReleaseMouseCapture();
        inspector=new StackPanel{Margin=new Thickness(16,14,16,13)};
        var side=Frame(narrow?(UIElement)inspector:Scroll(inspector),Brush("#0F2A3A"),Brush("#235266"),14);
        if(narrow){Grid.SetRow(side,1);side.Margin=new Thickness(0,12,0,0);}else{Grid.SetColumn(side,1);side.Margin=new Thickness(13,0,0,0);}
        grid.Children.Add(side);autofit=true;DrawGraph();Properties();
    }
    void SetZoom(double z){
        autofit=false;zoom=Math.Max(.08,Math.Min(2.25,z));
        canvas.LayoutTransform=new ScaleTransform(zoom,zoom);
        scaleText.Text=Math.Round(zoom*100)+"%";
    }
    void Fit(){
        if(stage.ActualWidth<=1||stage.ActualHeight<=1)return;
        SetZoom(Math.Min(1.55,Math.Min((stage.ActualWidth-3)/canvas.Width,(stage.ActualHeight-3)/canvas.Height)));
        graphScroll.ScrollToHome();autofit=true;
    }
    void ResetLayout(){
        if(screen!="Graph"||S(project,"mode")=="source")return;
        Mark();int i=0;
        foreach(var n in Nodes.Select(D)){
            var place=Entry(S(n,"id"));
            n["x"]=Recipe?Num(place,"x"):24+i%3*294;
            n["y"]=Recipe?Num(place,"y"):24+i/3*240;i++;
        }
        DrawGraph();Fit();
    }
    Border Glyph(Obj style){
        var pic=Frame(DrawIcon(S(style,"icon"),Brush(S(style,"color")),14),Brush("#7407192C"),Brushes.Transparent,6,0);
        pic.Width=pic.Height=28;pic.Margin=new Thickness(0,0,9,0);return pic;
    }
    void UpdateOutline(){
        if(outline==null)return;
        outline.Children.Clear();count.Text=Nodes.Count.ToString();
        foreach(var id in (Compact?layout.Keys.AsEnumerable():Nodes.Select(D).Select(n=>S(n,"id")))){
            var n=Node(id);if(n==null)continue;
            var row=Row();var sty=Entry(id);
            if(Compact)row.Children.Add(Glyph(sty));
            var label=T(Compact?S(sty,"title"):S(defs[S(n,"type")],"name"),small?12:14,id==selected?cream:text,true);
            label.VerticalAlignment=VerticalAlignment.Center;label.TextWrapping=TextWrapping.NoWrap;label.TextTrimming=TextTrimming.CharacterEllipsis;
            label.MaxWidth=small?116:162;row.Children.Add(label);
            var b=Flat("",()=>{SelectCard(id);nodeViews[id].BringIntoView();});
            b.Content=row;b.Height=42;b.HorizontalContentAlignment=HorizontalAlignment.Left;
            if(id==selected){b.Background=Brush("#493D2B");b.BorderBrush=gold;b.BorderThickness=new Thickness(1);}
            outline.Children.Add(b);
        }
        var add=Flat("+  Add node",NodePicker);add.Margin=new Thickness(0,7,0,0);outline.Children.Add(add);
    }
    void SelectCard(string id){
        selected=id;
        foreach(var kv in nodeViews)kv.Value.BorderBrush=kv.Key==selected?gold:line;
        UpdateOutline();Properties();
    }
    void DrawGraph(){
        if(canvas==null)return;
        canvas.Children.Clear();pins.Clear();nodeViews.Clear();wires.Clear();
        double right=300,bottom=190;bool compact=Compact;
        foreach(var n in Nodes.Select(D)){
            string id=S(n,"id"),type=S(n,"type");Obj d;if(!defs.TryGetValue(type,out d))continue;
            double x=Num(n,"x"),y=Num(n,"y");
            var ins=D(Get(d,"inputs"));var outs=D(Get(d,"outputs"));var style=Entry(id);
            int rows=Math.Max(ins.Count,outs.Count);
            double w=compact?224:204,h=compact?136:56+Math.Max(1,rows)*27;
            right=Math.Max(right,x+w+24);bottom=Math.Max(bottom,y+h+24);
            var inside=new Canvas();
            var box=Frame(inside,Brush("#122E40"),selected==id?gold:line,12);
            box.Height=h;box.Width=w;box.Cursor=Cursors.Hand;
            box.Effect=new System.Windows.Media.Effects.DropShadowEffect{Color=Colors.Black,Opacity=.49,BlurRadius=3,ShadowDepth=3,Direction=270};
            var row=Row();row.Margin=new Thickness(12,0,6,0);
            if(compact)row.Children.Add(Glyph(style));
            var name=T(compact?S(style,"title"):S(d,"name"),compact?16:13,cream,true);name.MaxWidth=compact?166:183;
            name.VerticalAlignment=VerticalAlignment.Center;row.Children.Add(name);
            var header=Frame(row,compact?Brush(S(style,"tint")):Brush("#1A4353"),Brushes.Transparent,0,0);
            header.Height=compact?59:44;header.Width=w-2;header.CornerRadius=new CornerRadius(11,11,0,0);inside.Children.Add(header);
            if(compact)DescribeCard(inside,id);
            Action<string,string,bool,double,double> port=(key,kind,output,px,py)=>{
                var mark=Flat("",()=>{
                    if(output){pendingNode=id;pendingPin=key;SelectCard(id);SetStatus("Choose a "+kind+" input   ·   Esc to cancel");}
                    else Connect(id,key);
                });
                mark.ToolTip=(output?"Output":"Input")+"   ·   "+key+"   ·   "+kind;
                mark.Height=24;mark.Width=24;mark.Margin=new Thickness(0);mark.Padding=new Thickness(0);
                var glyph=new ShapePath{Fill=PinColor(kind),Stroke=shell,StrokeThickness=1,
                    Data=kind=="exec"?Geometry.Parse("M1,1 L14,8 1,15 Z"):kind=="bool"?Geometry.Parse("M8,0 L16,8 8,16 0,8 Z"):(Geometry)new EllipseGeometry(new Point(8,8),7,7)};
                if(kind=="exec"&&(py==0||py==h))glyph.LayoutTransform=new RotateTransform(90);
                mark.Content=glyph;Canvas.SetLeft(mark,px-13);Canvas.SetTop(mark,py-13);
                inside.Children.Add(mark);pins[id+(output?"/out/":"/in/")+key]=new Point(x+px,y+py);
                if(!compact){
                    var caption=T(key,11,muted);caption.Width=86;caption.TextAlignment=output?TextAlignment.Right:TextAlignment.Left;
                    Canvas.SetLeft(caption,output?w-101:13);Canvas.SetTop(caption,py-12);inside.Children.Add(caption);
                }
            };
            if(compact){
                foreach(var kv in D(Get(style,"ports"))){
                    string[] bits=kv.Key.Split('/');bool output=bits[0]=="out";var loc=L(kv.Value);
                    port(bits[1],S(output?outs:ins,bits[1]),output,Convert.ToDouble(loc[0]),Convert.ToDouble(loc[1]));
                }
            }else{
                int i=0;foreach(var kv in ins)port(kv.Key,(string)kv.Value,false,0,61+i++*27);
                i=0;foreach(var kv in outs)port(kv.Key,(string)kv.Value,true,w,61+i++*27);
            }
            Canvas.SetLeft(box,x);Canvas.SetTop(box,y);
            System.Windows.Controls.Panel.SetZIndex(box,2);canvas.Children.Add(box);nodeViews[id]=box;
            Point start=new Point();bool moving=false;
            box.MouseLeftButtonDown+=(s,e)=>{SelectCard(id);start=e.GetPosition(canvas);moving=false;box.CaptureMouse();e.Handled=true;};
            box.MouseMove+=(s,e)=>{
                if(!box.IsMouseCaptured)return;var delta=e.GetPosition(canvas)-start;
                if(!moving){if(delta.Length<4)return;moving=true;Mark();}
                double nx=Math.Max(12,x+delta.X),ny=Math.Max(12,y+delta.Y);
                var shift=new Vector(nx-Num(n,"x"),ny-Num(n,"y"));
                n["x"]=nx;n["y"]=ny;Canvas.SetLeft(box,nx);Canvas.SetTop(box,ny);
                foreach(var key in pins.Keys.Where(k=>k.StartsWith(id+"/",StringComparison.Ordinal)).ToList())pins[key]+=shift;
                DrawWires();
            };
            box.MouseLeftButtonUp+=(s,e)=>{if(box.IsMouseCaptured){box.ReleaseMouseCapture();if(moving)DrawGraph();e.Handled=true;}};
            box.MouseRightButtonUp+=(s,e)=>{SelectCard(id);OpenMenu();e.Handled=true;};
        }
        canvas.Width=right;canvas.Height=bottom;
        DrawWires();UpdateOutline();RefreshChecks();if(autofit)Fit();
    }
    void DrawWires(){
        foreach(var w in wires)canvas.Children.Remove(w);wires.Clear();
        foreach(var e in Edges.Select(D)){
            Point a,b;string from=S(e,"from"),to=S(e,"to");
            if(!pins.TryGetValue(from+"/out/"+S(e,"out"),out a)||!pins.TryGetValue(to+"/in/"+S(e,"in"),out b))continue;
            bool vertical=Compact&&from=="racers"&&to=="set";
            var d=vertical?new Vector(0,Math.Max(30,Math.Abs(b.Y-a.Y)*.5)):new Vector(Math.Max(30,Math.Abs(b.X-a.X)*.5),0);
            var g=new PathGeometry();var fig=new PathFigure{StartPoint=a};fig.Segments.Add(new BezierSegment(a+d,b-d,b,true));g.Figures.Add(fig);
            var spec=defs[S(Node(from),"type")];var path=new ShapePath{Data=g,Stroke=PinColor(S(D(Get(spec,"outputs")),S(e,"out"))),StrokeThickness=2.8,Cursor=Cursors.Hand,ToolTip="Right-click to disconnect"};
            System.Windows.Controls.Panel.SetZIndex(path,1);
            path.MouseRightButtonUp+=(o,ev)=>{Mark();Edges.Remove(e);DrawGraph();Properties();ev.Handled=true;};
            canvas.Children.Add(path);wires.Add(path);
        }
    }
}
}
