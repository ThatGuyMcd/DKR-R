using System;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.IO;
using Obj = System.Collections.Generic.Dictionary<string, object>;
using IO = System.IO.Path;

namespace CmcLab {
public partial class LabWindow {
    Slider amountSlider;
    TextBlock summary;
    Obj Amount {get{
        var key=S(D(Get(Node("value")??new Obj(),"params")),"setting");
        return L(Get(project,"settings")).Select(D).FirstOrDefault(o=>S(o,"id")==key&&S(o,"kind")=="number");
    }}
    Obj Group {get{return D(Get(Node("racers"),"params"));}}
    Obj AmountWire {get{return Edges.Select(D).FirstOrDefault(e=>S(e,"to")=="set"&&S(e,"in")=="amount");}}
    void ToggleAmount(){
        CommitEdit();var edge=AmountWire;Mark();CancelWire();
        if(edge==null)Edges.Add(O("from","value","out","value","to","set","in","amount"));
        else Edges.Remove(edge);
        selected=edge==null?"value":"set";DrawGraph();Properties();
    }
    void RefreshChecks(){
        undoButton.IsEnabled=undo.Count!=0;redoButton.IsEnabled=redo.Count!=0;
        bool recipe=Compact,missing=recipe&&AmountWire==null;
        repair.Content=recipe?(missing?"Reconnect amount":"Disconnect amount"):"+ Add node";
        var bar=(DockPanel)((FrameworkElement)undoButton.Parent).Parent;
        ((TextBlock)bar.Children[bar.Children.Count-1]).Text=Nodes.Count+" nodes / "+Edges.Count+" wires";
        bool intact=recipe&&Amount!=null&&Edges.Count==6&&!missing&&
            new[]{"event/next/guard/in","race/value/guard/condition","guard/true/racers/in","racers/body/set/in","racers/racer/set/racer","value/value/set/amount"}
                .All(k=>Edges.Select(D).Any(e=>String.Join("/",S(e,"from"),S(e,"out"),S(e,"to"),S(e,"in"))==k));
        checkText.Foreground=!recipe||intact?teal:accent;
        checkText.Text=!recipe?"✓   Validate project":missing?"⚠   Connect starting amount":intact?"✓   Recipe checks passed":"⚠   Check recipe connections";
    }
    void DescribeCard(Canvas inner,string id){
        var setting=Amount??new Obj();
        Action<string,double,double,Brush,bool> lineAt=(s,x,y,c,bold)=>{
            var t=T(s,15,c,bold);t.MaxWidth=196;t.TextWrapping=TextWrapping.NoWrap;t.TextTrimming=TextTrimming.CharacterEllipsis;
            Canvas.SetTop(t,y);Canvas.SetLeft(t,x);inner.Children.Add(t);
        };
        if(id=="value"){
            lineAt("Default",16,73,muted,false);
            var v=T(S(setting,"default","?"),23,gold,true);Canvas.SetRight(v,16);Canvas.SetTop(v,67);inner.Children.Add(v);
            lineAt("Player setting  ·  "+S(setting,"min")+" – "+S(setting,"max"),16,101,muted,false);
        }else if(id=="set"||id=="racers"){
            bool loop=id=="racers";
            lineAt(loop?S(Group,"filter"):AmountWire==null?"Connect amount":S(setting,"default","?")+" bananas",16,68,loop?PinColor("racer"):teal,true);
            lineAt(loop?"Up to "+S(Group,"limit")+" racers":"Per selected racer",16,93,muted,false);
        }else lineAt(S(Entry(id),"hint"),16,72,muted,false);
    }
    void Divider(){inspector.Children.Add(new Border{Height=1,Background=line,Margin=new Thickness(0,14,0,12)});}
    void UpdateSummary(){
        if(summary==null||!Compact)return;
        summary.Text=AmountWire==null?"Reconnect the amount to use the player setting.":Edges.Count!=6?"Check the missing connections.":S(Group,"filter")+" start eligible races with "+S(Amount??new Obj(),"default","?")+" bananas.";
    }
    void RecipeInspector(){
        inspector.Children.Clear();var option=Amount;
        if(option==null||Num(option,"max")<=Num(option,"min")){GeneralInspector();return;}
        if(!layout.ContainsKey(selected??""))selected="value";
        var style=Entry(selected);var head=new DockPanel();
        var tag=Frame(T("  Race setup  ",11,teal),Brush("#164039"),Brush("#24745F"),6);tag.VerticalAlignment=VerticalAlignment.Center;
        DockIn(head,tag,Dock.Right);
        var label=T("INSPECTOR",small?21:25,cream);label.FontFamily=racing;head.Children.Add(label);inspector.Children.Add(head);
        var line1=Row();line1.Margin=new Thickness(0,9,0,4);line1.Children.Add(Glyph(style));
        line1.Children.Add(T(S(style,"title"),15,cream,true));inspector.Children.Add(line1);
        inspector.Children.Add(T(S(style,"help"),13,muted));Divider();
        var heading=new DockPanel();var value=T(S(option,"default"),14,gold,true);
        value.TextAlignment=TextAlignment.Center;value.Width=40;
        DockIn(heading,Frame(value,Brush("#4B3820"),Brushes.Transparent,6,0),Dock.Right);
        heading.Children.Add(T(S(option,"name"),13,text,true));inspector.Children.Add(heading);
        var slide=new Slider{Minimum=Num(option,"min"),Maximum=Num(option,"max"),Value=Num(option,"default"),
            IsSnapToTickEnabled=true,TickFrequency=1,IsMoveToPointEnabled=true,Style=(Style)FindResource("GoldTrack"),Margin=new Thickness(0,6,0,0)};
        amountSlider=slide;bool grouped=false;
        slide.PreviewMouseLeftButtonUp+=(s,e)=>grouped=false;slide.LostMouseCapture+=(s,e)=>grouped=false;
        slide.ValueChanged+=(s,e)=>{
            if(!grouped)Mark();grouped=slide.IsMouseCaptureWithin;
            option["default"]=(int)Math.Round(slide.Value);value.Text=S(option,"default");
            DrawGraph();UpdateSummary();UpdateTitle();
        };
        inspector.Children.Add(slide);
        var limits=new DockPanel();DockIn(limits,T(S(option,"max"),12,muted),Dock.Right);limits.Children.Add(T(S(option,"min"),12,muted));inspector.Children.Add(limits);
        inspector.Children.Add(T("Apply to",13,text,true));
        var audience=Flat(S(Group,"filter"),()=>{});audience.Background=shell;audience.Foreground=text;audience.BorderThickness=new Thickness(1);
        audience.Padding=new Thickness(9);audience.HorizontalContentAlignment=HorizontalAlignment.Stretch;
        var drop=new DockPanel();DockIn(drop,T("⌄",14,cream),Dock.Right);var filter=T(S(Group,"filter"),14,text);drop.Children.Add(filter);audience.Content=drop;
        audience.Click+=(s,e)=>{
            var menu=new ContextMenu{PlacementTarget=audience,Placement=System.Windows.Controls.Primitives.PlacementMode.Bottom,MinWidth=audience.ActualWidth};
            foreach(var f in new[]{"Human players","CPU racers","Everyone"}){
                var choice=new MenuItem{Header=f,IsChecked=S(Group,"filter")==f};
                choice.Click+=(sender,ev)=>{if(f==S(Group,"filter"))return;Mark();Group["filter"]=f;filter.Text=f;DrawGraph();UpdateSummary();UpdateTitle();};menu.Items.Add(choice);
            }
            menu.IsOpen=true;
        };
        inspector.Children.Add(audience);Divider();
        Field(inspector,"Mod name",S(Meta,"name"),v=>{if(v!=S(Meta,"name")){Mark();Meta["name"]=v;UpdateTitle();RefreshChecks();}});
        Field(inspector,"Author",String.Join(", ",L(Get(Meta,"authors"))),v=>{Mark();Meta["authors"]=v.Split(',').Select(x=>(object)x.Trim()).ToList();UpdateTitle();RefreshChecks();});
        inspector.Children.Add(T(S(Meta,"id"),11,muted));Divider();
        inspector.Children.Add(T("W H A T   T H I S   D O E S",11,gold,true));summary=T("",14,cream);inspector.Children.Add(summary);UpdateSummary();
        inspector.Children.Add(Flat("All ports and parameters  →",()=>{detailed=true;Show("Graph");}));
    }
    void CaptureStudio(string file,int w,int h){
        MakeShell(w);Show(screen);
        studio.Measure(new Size(w,h));studio.Arrange(new Rect(0,0,w,h));studio.UpdateLayout();
        if(screen=="Graph"){Fit();studio.UpdateLayout();}
        var bg=new DrawingVisual();
        using(var ctx=bg.RenderOpen()){
            ctx.DrawRectangle(Background,null,new Rect(0,0,w,h));
            ctx.DrawRectangle(new VisualBrush(studio){Stretch=Stretch.Fill},null,new Rect(studio.Margin.Left,studio.Margin.Top,studio.ActualWidth,studio.ActualHeight));
        }
        var image=new RenderTargetBitmap(w,h,96,96,PixelFormats.Pbgra32);image.Render(bg);
        var encoder=new PngBitmapEncoder();encoder.Frames.Add(BitmapFrame.Create(image));
        using(var output=File.Create(file))encoder.Save(output);
    }
    void StudioSmoke(string report){
        string dir=IO.GetDirectoryName(IO.GetFullPath(report));
        Show("Graph");amountSlider.Value=5;
        if(Num(Amount,"default")!=5)throw new Exception("Slider is disconnected");
        CaptureStudio(IO.Combine(dir,"Windows-Graph.png"),1440,900);
        ToggleAmount();if(AmountWire!=null||wires.Count!=5)throw new Exception("Disconnect failed");
        ToggleAmount();if(AmountWire==null||wires.Count!=6)throw new Exception("Reconnect failed");
        Undo();if(AmountWire!=null)throw new Exception("Undo failed");Redo();
        if(!D(Get(WithSnapshot("preview"),"files")).ContainsKey("main.c"))throw new Exception("Broken recipe");
        CaptureStudio(IO.Combine(dir,"Windows-Compact.png"),770,1030);
        Show("Assets");CaptureStudio(IO.Combine(dir,"Windows-Assets.png"),1440,900);
        Show("Expert");CaptureStudio(IO.Combine(dir,"Windows-Expert.png"),1440,900);
        Show("Home");CaptureStudio(IO.Combine(dir,"Windows-Quick.png"),1280,800);
        Show("Graph");CaptureStudio(IO.Combine(dir,"Windows-Laptop.png"),1280,800);
    }
}
}
