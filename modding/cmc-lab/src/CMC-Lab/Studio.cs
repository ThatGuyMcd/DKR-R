using System;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;
using System.Windows.Markup;
using System.Windows.Controls.Primitives;
using System.IO;
using Obj = System.Collections.Generic.Dictionary<string, object>;
using IO = System.IO.Path;
using ShapePath = System.Windows.Shapes.Path;

namespace CmcLab {
public partial class LabWindow {
    FontFamily racing, jump;
    Obj layout;
    StackPanel outline;
    Button graphButton, quickButton, layoutButton;
    Grid railGrid;
    TextBlock section, count;
    ImageSource logo;
    bool narrow, small, detailed;
    Grid studio;
    System.Windows.Controls.Primitives.UniformGrid modes;
    TextBlock sdkLabel,scope;
    readonly SolidColorBrush teal=Brush("#41E2C5"), gold=Brush("#FFB932");
    readonly string[] pages={"Home","Graph","Settings","Tools UI","Library","Build","Expert","Assets"};
    static readonly string[] labels={"Quick Create","Visual Graph","Settings","Tools UI","Library","Build & Export","Expert Source","Assets"};

    static void DockIn(DockPanel host,UIElement item,Dock side){
        DockPanel.SetDock(item,side);host.Children.Add(item);
    }
    static Border Frame(UIElement ui,Brush fill,Brush edge,int radius=12,int stroke=1){
        return new Border{Child=ui,Background=fill,BorderBrush=edge,CornerRadius=new CornerRadius(radius),BorderThickness=new Thickness(stroke)};
    }
    static DrawingBrush Tiles(bool dots){
        var group=new DrawingGroup();
        double size=dots?20:22;
        using(var dc=group.Open()){
            if(dots)dc.DrawEllipse(Brush("#295064"),null,new Point(10,10),1,1);
            else {
                dc.DrawRectangle(Brush("#14FFFFFF"),null,new Rect(0,0,11,11));
                dc.DrawRectangle(Brush("#14FFFFFF"),null,new Rect(11,11,11,11));
            }
        }
        return new DrawingBrush(group){TileMode=TileMode.Tile,ViewportUnits=BrushMappingMode.Absolute,
            ViewboxUnits=BrushMappingMode.Absolute,Viewbox=new Rect(0,0,size,size),Viewport=new Rect(0,0,size,size)};
    }
    ShapePath DrawIcon(string path,Brush color,double size=16){
        return new ShapePath{Data=Geometry.Parse(path),Stroke=color,StrokeThickness=1.5,
            StrokeStartLineCap=PenLineCap.Round,StrokeEndLineCap=PenLineCap.Round,StrokeLineJoin=PenLineJoin.Round,
            Height=size,Width=size,Stretch=Stretch.Uniform,VerticalAlignment=VerticalAlignment.Center};
    }
    Button Flat(string name,Action run){
        var b=B(name,run);b.Background=Brushes.Transparent;b.BorderThickness=new Thickness(0);
        b.Padding=new Thickness(6,4,6,4);b.Foreground=muted;b.Margin=new Thickness(1);return b;
    }
    Button Arcade(string title,string code,string color,Action act,bool active=false,bool primary=false){
        var b=B("",act);b.Margin=new Thickness(0);b.Height=narrow?40:45;b.Padding=new Thickness(0);
        b.Background=Brush(active?"#DC3021":color);b.BorderBrush=Brush(active?"#FFEAC0":"#36FFFFFF");
        b.BorderThickness=new Thickness(active?4:1,1,1,3);
        var row=Row();row.HorizontalAlignment=HorizontalAlignment.Center;
        Brush ink=primary?shell:cream;
        if(code!=""&&(!narrow||primary||title=="Save project")){
            var icon=DrawIcon(code,ink,15);icon.Margin=new Thickness(0,0,9,0);
            if(primary)icon.Fill=ink;
            row.Children.Add(icon);
        }
        var label=T(title.ToUpperInvariant(),small?16:19,ink);label.FontFamily=racing;
        label.TextWrapping=TextWrapping.NoWrap;label.VerticalAlignment=VerticalAlignment.Center;
        if(!primary)label.Effect=new System.Windows.Media.Effects.DropShadowEffect{BlurRadius=1,ShadowDepth=2,Direction=270,Opacity=.65};
        var face=new Grid{Background=(active||primary)?(Brush)Tiles(false):Brushes.Transparent};
        row.Children.Add(label);face.Children.Add(row);
        var fit=new Viewbox{Child=face,StretchDirection=StretchDirection.DownOnly,Margin=new Thickness(7,0,7,0)};
        b.Content=fit;return b;
    }
    void BuildShell(){
        var assembly=typeof(LabWindow).Assembly;
        using(var stream=assembly.GetManifestResourceStream("Studio.xaml"))
            Resources.MergedDictionaries.Add((ResourceDictionary)XamlReader.Load(stream));
        string theme=IO.Combine(root,"fallback","theme")+IO.DirectorySeparatorChar;
        var address=new Uri(theme);
        racing=new FontFamily(address,"./#Racing Banana");
        jump=new FontFamily(address,"./#Jumpman");
        logo=new BitmapImage(new Uri(IO.Combine(theme,"logo.png")));
        Background=new ImageBrush(new BitmapImage(new Uri(IO.Combine(theme,"sky.png")))){Stretch=Stretch.UniformToFill};
        layout=Parse(File.ReadAllText(IO.Combine(root,"registry","starting-layout.json")));
        selected="value";MakeShell(Width);
        SizeChanged+=(s,e)=>{
            double w=e.NewSize.Width;
            if(w>0 && (narrow!=(w<1060)||small!=(w<1280))){
                Safe(()=>{CommitEdit();MakeShell(w);Show(screen);});
            }
        };
    }
    double studioWidth;
    void MakeShell(double width){
        studioWidth=width;
        narrow=width<1060;small=width<1280;
        studio=new Grid{Margin=new Thickness(narrow?9:small?13:23)};
        if(narrow){
            studio.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});
            studio.RowDefinitions.Add(new RowDefinition());
        }else{
            studio.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(small?196:252)});
            studio.ColumnDefinitions.Add(new ColumnDefinition());
        }
        railGrid=new Grid{Margin=narrow?new Thickness(9,2,9,2):new Thickness(small?10:16,0,small?10:16,10)};
        var rail=Frame(railGrid,Brush("#E3071D29"),Brush("#FFB41E"),17,2);
        rail.Margin=narrow?new Thickness(0,0,0,9):new Thickness(0,0,small?11:18,0);
        studio.Children.Add(rail);
        var outer=new DockPanel{Margin=new Thickness(small?12:17,0,small?12:17,0)};
        var back=Frame(outer,Brush("#F509161F"),Brush("#21A69A"),17,2);
        if(narrow)Grid.SetRow(back,1);else Grid.SetColumn(back,1);
        studio.Children.Add(back);
        var head=new DockPanel{Height=narrow?68:small?81:94,LastChildFill=true};
        var actions=Row();actions.VerticalAlignment=VerticalAlignment.Center;
        var save=Arcade("Save project","M9,1 V12 M5,8 L9,12 13,8 M2,12 V16 H16 V12","#0A6EA1",Save);
        var build=Arcade("Build .NRM","M3,1 L15,9 3,17 Z","#FFBE32",()=>{CommitEdit();Show("Build");StartBuild();},false,true);
        save.Width=small?166:202;build.Width=small?150:177;build.Margin=new Thickness(10,0,0,0);
        actions.Children.Add(save);actions.Children.Add(build);DockIn(head,actions,narrow?Dock.Left:Dock.Right);
        var menu=Flat("•••",()=>OpenMenu());menu.ToolTip="File, editor tools and other screens";menu.FontSize=17;
        if(narrow)DockIn(head,menu,Dock.Right);
        var title=new StackPanel{VerticalAlignment=VerticalAlignment.Center,Margin=new Thickness(2,0,11,0)};
        section=T("",11,Brush("#90DCD4"),true);
        crumb=T("",small?31:40,Brush("#ED3926"));crumb.TextWrapping=TextWrapping.NoWrap;
        crumb.FontFamily=jump;crumb.Margin=new Thickness(0,0,0,2);
        var outlined=new Grid{Margin=new Thickness(3,0,3,0)};
        foreach(var offset in new[]{new Point(0,3),new Point(-1,0),new Point(1,0),new Point(0,-1),new Point(0,1)}){
            var copy=T("",crumb.FontSize,offset.Y==3?Brush("#814000"):gold);
            copy.FontFamily=jump;copy.Margin=crumb.Margin;copy.TextWrapping=TextWrapping.NoWrap;
            copy.SetBinding(TextBlock.TextProperty,new System.Windows.Data.Binding("Text"){Source=crumb});
            copy.RenderTransform=new TranslateTransform(offset.X*1.4,offset.Y*1.4);outlined.Children.Add(copy);
        }
        outlined.Children.Add(crumb);
        title.Children.Add(section);title.Children.Add(new Viewbox{Child=outlined,StretchDirection=StretchDirection.DownOnly,HorizontalAlignment=HorizontalAlignment.Left});
        if(!narrow)head.Children.Add(title);else head.Children.Add(new Grid());
        DockIn(outer,head,Dock.Top);
        var stripe=new DockPanel{Height=2,Background=Brush("#234555"),Margin=new Thickness(0,0,0,13)};
        DockIn(stripe,new Rectangle{Fill=gold,Width=42},Dock.Left);
        DockIn(stripe,new Rectangle{Fill=Brush("#11988E"),Width=149},Dock.Left);stripe.Children.Add(new Grid());
        DockIn(outer,stripe,Dock.Top);
        var footer=new DockPanel{Height=40};
        modes=new System.Windows.Controls.Primitives.UniformGrid{Rows=1,Margin=new Thickness(0,0,0,9)};
        DockIn(outer,modes,Dock.Top);
        scope=T("Offline only   ·   US v77 / v80",12,muted);scope.VerticalAlignment=VerticalAlignment.Center;
        scope.Name="Scope";DockIn(footer,scope,Dock.Right);
        status=T("●  Ready",12,teal,true);status.TextWrapping=TextWrapping.NoWrap;status.TextTrimming=TextTrimming.CharacterEllipsis;
        status.VerticalAlignment=VerticalAlignment.Center;footer.Children.Add(status);DockIn(outer,footer,Dock.Bottom);
        body=new Grid();outer.Children.Add(body);
        Content=studio;
    }
    void UpdateTitle(){
        crumb.Text=(S(Meta,"name","Untitled")+(dirty?" *":"")).ToUpperInvariant();
        section.Text=labels[Math.Max(0,Array.IndexOf(pages,screen))].ToUpperInvariant();
        if(sdkLabel!=null)sdkLabel.Text="●  DKR-R   •   SDK "+S(project,"sdk");
        scope.Text=(Bool(Target,"development")?"Development":"SDK "+S(project,"sdk"))+"   ·   "+String.Join(" / ",L(Get(Target,"revisions")));
        status.Text="●  "+S(Meta,"name","Project")+(dirty?"  ·  Unsaved":"");
    }
    void RefreshChrome(){
        UpdateTitle();railGrid.Children.Clear();outline=null;
        modes.Children.Clear();
        foreach(int i in new[]{2,3,4,7,6,5}){
            string tab=pages[i];var mode=Flat(narrow&&tab=="Build"?"Build":narrow&&tab=="Expert"?"Expert":labels[i],()=>Navigate(tab));
            mode.FontSize=narrow?11:13;mode.Height=32;mode.Padding=new Thickness(2);
            mode.Background=tab==screen?Brush("#155D5A"):Brush("#102936");
            mode.Foreground=tab==screen?cream:(tab=="Assets"?teal:text);
            mode.BorderThickness=new Thickness(1);mode.BorderBrush=tab==screen?teal:line;modes.Children.Add(mode);
        }
        var brand=new Image{Source=logo,Stretch=Stretch.Uniform,Margin=new Thickness(-6,4,-6,0)};
        quickButton=Arcade("Quick Create","M7,3 L9,8 14,10 9,12 7,17 5,12 0,10 5,8 Z M15,1 V6 M12,4 H18","#149F90",()=>Navigate("Home"),screen=="Home");
        graphButton=Arcade("Visual Graph","M1,2 H6 V7 H1 Z M12,11 H17 V16 H12 Z M6,5 H9 Q14,5 14,11","#0A6EA1",()=>Navigate("Graph"),screen=="Graph");
        if(narrow){
            var row=new Grid{Height=65};railGrid.Children.Add(row);
            foreach(double size in new[]{.88,1.0,1.0})row.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(size,GridUnitType.Star)});
            int col=0;
            foreach(FrameworkElement item in new FrameworkElement[]{brand,quickButton,graphButton}){
                Grid.SetColumn(item,col++);item.Margin=new Thickness(5);row.Children.Add(item);
            }
            return;
        }
        var rail=new DockPanel();railGrid.Children.Add(rail);
        DockIn(rail,brand,Dock.Top);
        var tagline=T("C U S T O M   M A G I C   C O D E   L A B",small?8:10,cream,true);
        tagline.HorizontalAlignment=HorizontalAlignment.Center;tagline.Margin=new Thickness(0,-3,0,19);DockIn(rail,tagline,Dock.Top);
        DockIn(rail,quickButton,Dock.Top);graphButton.Margin=new Thickness(0,9,0,18);DockIn(rail,graphButton,Dock.Top);
        var bottom=new StackPanel();
        var links=Row();links.HorizontalAlignment=HorizontalAlignment.Center;
        links.Children.Add(Flat("Open",Open));links.Children.Add(Flat("Save as",SaveAs));links.Children.Add(Flat("More ▾",OpenMenu));bottom.Children.Add(links);
        layoutButton=Arcade("Reset layout","M1,6 V1 H6 M12,1 H17 V6 M17,12 V17 H12 M6,17 H1 V12","#143749",ResetLayout);
        layoutButton.Height=39;layoutButton.Margin=new Thickness(0,6,0,9);layoutButton.Visibility=screen=="Graph"&&S(project,"mode")!="source"?Visibility.Visible:Visibility.Collapsed;
        bottom.Children.Add(layoutButton);
        sdkLabel=T("●  DKR-R   •   SDK "+S(project,"sdk"),12,muted,true);sdkLabel.HorizontalAlignment=HorizontalAlignment.Center;bottom.Children.Add(sdkLabel);
        DockIn(rail,bottom,Dock.Bottom);
        DockIn(rail,new Border{Height=1,Background=line,Margin=new Thickness(0,3,0,12)},Dock.Top);
        var cap=new DockPanel{Margin=new Thickness(0,0,0,8)};count=T("",12,muted,true);DockIn(cap,count,Dock.Right);
        cap.Children.Add(T(screen=="Graph"&&S(project,"mode")!="source"?"G R A P H   O U T L I N E":"W O R K S P A C E",small?9:10,gold,true));
        DockIn(rail,cap,Dock.Top);
        outline=new StackPanel();rail.Children.Add(Scroll(outline));
        if(screen=="Assets"){
            outline.Children.Add(B("3D model viewer",OpenViewer));
            outline.Children.Add(B("Build Billboard++",()=>New("sdk:billboard-plus-plus")));
            outline.Children.Add(B("Export sculpted pack",()=>RunArt(true,true)));
            outline.Children.Add(T("Eight plants and seven balloons with two levels of detail.",13,muted));
        }else if(screen!="Graph"||S(project,"mode")=="source"){
            outline.Children.Add(T(S(Meta,"name","Project"),19,cream,true));
            outline.Children.Add(T(S(project,"mode")=="source"?"SDK example":"Visual recipe",12,teal,true));
            outline.Children.Add(T(S(Meta,"description"),14,muted));
            outline.Children.Add(B("Export source ZIP",ExportSource));
            outline.Children.Add(B("3D model viewer",OpenViewer));
            outline.Children.Add(B("Swap artwork",()=>Navigate("Assets")));
        }
    }
    void Navigate(string tab){CommitEdit();Show(tab);}
    void OpenMenu(){
        var menu=new ContextMenu{Background=shell,Foreground=text,BorderBrush=line,Placement=PlacementMode.MousePoint};
        Action<string,Action> add=(name,fn)=>{var it=new MenuItem{Header=name,Padding=new Thickness(10,6,10,6)};it.Click+=(s,e)=>Safe(fn);menu.Items.Add(it);};
        add("Open project…",Open);add("Save as…",SaveAs);
        for(int i=2;i<pages.Length;i++){string tab=pages[i];add(labels[i],()=>Navigate(tab));}
        if(screen=="Graph"&&S(project,"mode")!="source"){
            menu.Items.Add(new Separator());
            add("Nodes and graphs…",NodePicker);add("Validate project",ValidateGraph);
            add("Reset layout",ResetLayout);add("Delete selected node",DeleteNode);
            add("Cancel connection",CancelWire);
            if(Recipe)add(detailed?"Show recipe cards":"Show all ports",()=>{detailed=!detailed;Show("Graph");});
        }
        menu.IsOpen=true;
    }
    void NodePicker(){
        var left=Column();var dialog=new Window{Title="Nodes and graphs",Width=415,Height=600,Owner=this,Background=bg,
            WindowStartupLocation=WindowStartupLocation.CenterOwner};
        foreach(var g in L(Get(project,"graphs")).Select(D)){
            string id=S(g,"id");
            left.Children.Add(B(S(g,"name"),()=>{dialog.Close();D(project["editor"])["activeGraphId"]=id;GoTo(id,null);}));
        }
        left.Children.Add(B("+ New graph",()=>{
            dialog.Close();Mark();string id=Guid.NewGuid().ToString("N");
            L(project["graphs"]).Add(O("id",id,"name","Graph "+(L(project["graphs"]).Count+1),"nodes",new System.Collections.Generic.List<object>(),"edges",new System.Collections.Generic.List<object>()));
            D(project["editor"])["activeGraphId"]=id;GoTo(id,null);
        }));
        left.Children.Add(T("Search nodes",14,cream,true));var query=Box("");left.Children.Add(query);
        palette=Column();var panel=new DockPanel();DockIn(panel,left,Dock.Top);panel.Children.Add(Scroll(palette));
        query.TextChanged+=(s,e)=>FillPalette(query.Text);FillPalette("");
        dialog.Content=panel;dialog.Loaded+=(s,e)=>query.Focus();
        palette.AddHandler(Button.ClickEvent,new RoutedEventHandler((s,e)=>dialog.Close()));dialog.ShowDialog();
    }
    void QuickCreate(){
        var page=Column();body.Children.Add(Scroll(page));
        page.Children.Add(T("QUICK CREATE",28,cream,true));page.Children.Add(T("Choose a starter or continue your current project.",15,muted));
        var row=Row();row.Children.Add(B("Open project…",Open));row.Children.Add(B("Continue editing",()=>Show("Graph"),true));row.Children.Add(B("Library",()=>Show("Library")));page.Children.Add(row);
        var cards=new System.Windows.Controls.Primitives.UniformGrid{Columns=studioWidth<670?1:(narrow?2:3)};page.Children.Add(cards);
        foreach(var t in L(Get(catalog,"templates")).Select(D).Where(t=>S(t,"mode")=="graph")){
            string id=S(t,"id");var c=Column();c.Children.Add(T(id=="race-practice"?"DEVELOPMENT":"RECIPE",11,teal,true));
            c.Children.Add(T(S(t,"name"),20,cream,true));var d=T(S(t,"description"),14,muted);d.MinHeight=54;c.Children.Add(d);
            c.Children.Add(B(id=="blank"?"Create project":"Use recipe",()=>New(id),true));cards.Children.Add(Panel(c));
        }
    }
}
}
