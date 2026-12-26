using System;
using System.Linq;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Controls;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using Microsoft.Win32;
using Obj = System.Collections.Generic.Dictionary<string, object>;
using IO = System.IO.Path;

namespace CmcLab {
public partial class LabWindow {
    readonly List<object> artRules=new List<object>();
    string artId="my-art-pack",assetQuery="balloon",assetKind="sprite",artResult="";
    string artTarget="ASSET_SPRITE_OBJECTS_BALLOONBOOST";
    static string Friendly(string name){
        var clean=name.Replace("ASSET_OBJECTMODEL_","").Replace("ASSET_SPRITE_","").Replace("OBJECTS_","")
            .Replace("BALLOON","BALLOON ").Replace("MISSLE","MISSILE").Replace("BEACHTREE","BEACH TREE").Replace("BLUEBERRYBUSH","BLUEBERRY BUSH");
        return CultureInfo.InvariantCulture.TextInfo.ToTitleCase(clean.Replace('_',' ').ToLowerInvariant().Trim());
    }
    void OpenViewer(){Process.Start(new ProcessStartInfo(IO.Combine(root,"fallback","preview","Billboard-Viewer.html")){UseShellExecute=true});}
    string ArtSummary(Obj r){
        var rows=L(r["rules"]).Select(D);
        return S(r,"id")+"   ·   "+rows.Count()+" replacements   ·   "+L(r["textures"]).Count+" textures   ·   "+
            (Num(r,"bytes")/1024).ToString("0.#")+" KiB\n"+String.Join("\n",rows.Take(4).Select(x=>
                Friendly(S(x,"source"))+"     "+(Num(x,"slot")>=0?"PNG slot "+S(x,"slot"):String.Join(" / ",L(x["triangles"]))+" triangles")));
    }
    async void RunArt(bool preset,bool write){
        if(busy)return;
        string file=null;
        try{
            CommitEdit();
            var spec=preset?O("preset","sculpted"):O("id",artId,"rules",artRules);
            string output=null;
            if(write){
                var dialog=new SaveFileDialog{FileName=preset?"Billboard-Sculpted":artId,DefaultExt=".dkrassets",Filter="DKR-R visual assets|*.dkrassets"};
                if(dialog.ShowDialog()!=true)return;
                output=dialog.FileName;if(File.Exists(output))throw new Exception("Choose a new pack filename to preserve the previous export.");
            }
            file=IO.Combine(work,Guid.NewGuid().ToString("N")+".json");Atomic(file,Serialize(spec));
            string revision=Serialize(spec);
            await RunAsync(()=>write?Engine("art",file,"--output",output):Engine("art",file),r=>{
                if(!preset&&revision!=Serialize(O("id",artId,"rules",artRules))){SetStatus("The pack has changed since this check.");return;}
                artResult=(write?"Exported   "+output+"\n":"SDK inspection passed\n")+ArtSummary(r);
                if(screen=="Assets")Show("Assets");SetStatus(write?"Asset pack exported":"Asset pack verified");
            });
        }catch(Exception ex){SetStatus(ex.Message);}
        finally{if(file!=null&&File.Exists(file))File.Delete(file);}
    }
    static double[] Triple(string raw){
        var v=raw.Split(',').Select(x=>double.Parse(x.Trim(),CultureInfo.InvariantCulture)).ToArray();
        if(v.Length!=3||v.Any(x=>double.IsInfinity(x)||double.IsNaN(x)))throw new Exception("Enter X, Y, Z coordinates");
        return v;
    }
    void AssetStudio(){
        var targets=D(catalog["assets"]);var page=Column();page.Margin=new Thickness(0);
        body.Children.Add(Scroll(page));
        var hero=new DockPanel();hero.Margin=new Thickness(15,9,15,9);
        var preset=Row();preset.VerticalAlignment=VerticalAlignment.Center;
        preset.Children.Add(B("View models",OpenViewer));
        preset.Children.Add(B("Export sculpted pack",()=>RunArt(true,true),true));
        if(!narrow)DockIn(hero,preset,Dock.Right);
        var heading=new StackPanel();var h=T("ASSET STUDIO",26,cream);h.FontFamily=racing;heading.Children.Add(h);
        heading.Children.Add(T("SDK 2.2    •    "+targets.Count+" targets    •    Offline Modern",13,teal,true));hero.Children.Add(heading);
        page.Children.Add(Frame(hero,Brush("#123544"),line));
        if(narrow)page.Children.Add(preset);
        var group=new Grid{Margin=new Thickness(0,12,0,0)};
        if(!narrow){
            group.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(38,GridUnitType.Star)});
            group.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(62,GridUnitType.Star)});
        }else{group.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});group.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});}
        page.Children.Add(group);
        var left=Column();var panelLeft=Frame(left,Brush("#102B3A"),line);group.Children.Add(panelLeft);
        left.Children.Add(T("1   Choose the original",18,cream,true));
        var switcher=Row();left.Children.Add(switcher);
        var find=Box(assetQuery);var results=new StackPanel();left.Children.Add(find);
        var choices=Scroll(results);choices.Height=narrow?170:252;left.Children.Add(choices);
        var right=Column();var panelRight=Frame(right,Brush("#102B3A"),line);
        if(!narrow){Grid.SetColumn(panelRight,1);panelRight.Margin=new Thickness(12,0,0,0);}else{Grid.SetRow(panelRight,1);panelRight.Margin=new Thickness(0,12,0,0);}
        group.Children.Add(panelRight);
        right.Children.Add(T("2   Choose the replacement",18,cream,true));
        var chosen=T("",13,teal,true);right.Children.Add(chosen);
        Action fill=null;
        fill=()=>{
            results.Children.Clear();
            var term=assetQuery.Replace(" ","").ToUpperInvariant();
            var keys=targets.Keys.Where(k=>S(targets,k)==assetKind&&
                (k.Replace("_","").Contains(term)||Friendly(k).Replace(" ","").ToUpperInvariant().Contains(term))).OrderBy(k=>k).ToList();
            if(!keys.Contains(artTarget))artTarget=keys.FirstOrDefault()??"";
            chosen.Text=artTarget==""?"Select a matching target":artTarget;
            if(keys.Count==0)results.Children.Add(T("No matching targets. Try another name.",13,accent));
            foreach(string key in keys){
                var item=Flat(Friendly(key),()=>{artTarget=key;fill();});item.ToolTip=key;
                item.Height=35;item.HorizontalContentAlignment=HorizontalAlignment.Left;
                if(key==artTarget){item.Background=Brush("#4A3B26");item.Foreground=cream;item.BorderThickness=new Thickness(1);item.BorderBrush=gold;}
                results.Children.Add(item);
            }
        };
        foreach(string kind in new[]{"sprite","model"}){
            var b=B(kind=="sprite"?"2D billboards":"3D models",()=>{assetKind=kind;assetQuery="";artTarget="";Show("Assets");},kind==assetKind);
            switcher.Children.Add(b);
        }
        find.TextChanged+=(s,e)=>{assetQuery=find.Text;fill();};fill();
        var inputs=new System.Windows.Controls.Primitives.UniformGrid{Columns=2};
        Func<string,string,TextBox> edit=(name,initial)=>{
            var group1=new StackPanel{Margin=new Thickness(0,0,9,0)};group1.Children.Add(T(name,12,muted,true));
            var field=Box(initial);group1.Children.Add(field);inputs.Children.Add(group1);return field;
        };
        var course=edit("Course ID  ·  blank for all","");var position=edit("Sprite anchor  ·  X, Y, Z","");
        position.IsEnabled=assetKind=="sprite";var slot=edit("PNG tile or material slot","0");
        var scale=edit("GLB scale","1");var pivot=edit("GLB pivot  ·  X, Y, Z","0,0,0");
        right.Children.Add(inputs);
        right.Children.Add(T("PNG keeps the original UVs. GLB replaces the entire draw. Choose up to three models, nearest first.",13,muted));
        var actions=new WrapPanel();right.Children.Add(actions);
        foreach(string kind in new[]{"png","glb"}){
            actions.Children.Add(B(kind=="png"?"+ PNG repaint":"+ GLB model",()=>{
                if(artTarget=="")throw new Exception("Select an asset first");
                var r=O("source",artTarget,"kind",kind,"course",String.IsNullOrWhiteSpace(course.Text)?-1:Int32.Parse(course.Text));
                if(position.IsEnabled&&!String.IsNullOrWhiteSpace(position.Text)){
                    var xyz=Triple(position.Text);if(xyz.Any(x=>Math.Truncate(x)!=x))throw new Exception("Use whole numbers for the sprite anchor");
                    r["position"]=xyz.Select(x=>checked((int)x)).ToArray();
                }
                if(kind=="png")r["slot"]=Int32.Parse(slot.Text);
                else{r["scale"]=Double.Parse(scale.Text,CultureInfo.InvariantCulture);r["pivot"]=Triple(pivot.Text);}
                var dialog=new OpenFileDialog{Filter=kind=="png"?"PNG texture|*.png":"GLB model|*.glb",Multiselect=kind=="glb"};
                if(dialog.ShowDialog()!=true)return;
                if(dialog.FileNames.Length>3)throw new Exception("Choose one to three levels of detail");
                r["files"]=dialog.FileNames.Cast<object>().ToList();artRules.Add(r);artResult="";Show("Assets");
            },kind=="glb"));
        }
        var tray=Column();var frame=Frame(tray,Brush("#102B3A"),line);frame.Margin=new Thickness(0,12,0,0);page.Children.Add(frame);
        var tools=new WrapPanel();tray.Children.Add(tools);
        var id=Box(artId,v=>{artId=v;artResult="";});id.Width=165;id.Margin=new Thickness(0,4,10,4);
        tools.Children.Add(T("3   Pack   ",18,cream,true));tools.Children.Add(id);
        tools.Children.Add(B("Check pack",()=>RunArt(false,false)));tools.Children.Add(B("Export .dkrassets",()=>RunArt(false,true),true));
        foreach(var row in artRules.Select(D)){
            var bar=new DockPanel();DockIn(bar,B("Remove",()=>{artRules.Remove(row);artResult="";Show("Assets");}),Dock.Right);
            bar.Children.Add(T(Friendly(S(row,"source"))+"   ·   "+String.Join("  /  ",L(row["files"]).Select(f=>IO.GetFileName(f.ToString()))),14,text));
            tray.Children.Add(bar);
        }
        if(artResult!="")tray.Children.Add(T(artResult,13,teal,true));
        else tray.Children.Add(T("Export this queue before closing. Project saves exclude artwork. Place the pack in mods/visual-assets and restart the game.",13,muted));
    }
}
}
