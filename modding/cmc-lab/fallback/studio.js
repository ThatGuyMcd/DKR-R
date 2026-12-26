"use strict";
let fullGraph=false,studioObserver;
function sourceLinks(area,files,code,selector,render){
    const map=JSON.parse(files['node-source-map.json']||'{}'),links=el('select');
    links.setAttribute('aria-label','Source locations');
    for(const [key,site] of Object.entries(map).sort((a,b)=>a[1].start-b[1].start)){
        const [g,id]=key.split(':'),n=p.graphs.find(row=>row.id===g)?.nodes.find(item=>item.id===id);
        if(!n)continue;
        const opt=el('option','','L'+site.start+'   '+n.type+' · '+id);opt.value=key;links.append(opt);
    }
    if(!links.options.length)return;
    area.append(add(el('div','row'),links,btn('Find code',()=>{
        const site=map[links.value];selector.value=site.file;render();
        const lines=code.textContent.split('\n'),line=site.start-1;
        const mark=el('mark','',lines[line]);
        code.replaceChildren(document.createTextNode(lines.slice(0,line).join('\n')+'\n'),mark,document.createTextNode('\n'+lines.slice(line+1).join('\n')));
        mark.scrollIntoView({block:'center'});
    }),btn('Go to node',()=>{
        [graphId,selected]=links.value.split(':');pending=null;fullGraph=true;show('Graph');
        const node=nodeBy(selected);
        if(node&&world?.parentElement)world.parentElement.scrollTo(Math.max(0,node.x*zoom-100),Math.max(0,node.y*zoom-100));
    })));
}
const pageName=t=>({Home:'Quick Create',Graph:'Visual Graph',Expert:'Expert Source',Build:'Build & Export'})[t]||t;

function startStudio(){
    for(const tab of tabNames){
        const b=btn(pageName(tab),()=>show(tab));b.dataset.tab=tab;$('#nav').append(b);
    }
    for(const b of document.querySelectorAll('.switch button'))b.onclick=()=>show(b.dataset.tab);
    $('#openSmall').onclick=()=>$('#open').click();
}
function projectLinks(){
    const rail=$('#outline');
    rail.append(el('h3','','WORKSPACE'),btn('Open Billboard++',()=>create('sdk:billboard-plus-plus')),
        btn('3D model viewer',()=>window.open('/viewer','_blank','noopener')),btn('Check project',validate));
    if(tab!=='Assets')rail.append(btn('New asset pack',()=>show('Assets')));
    if(tab!=='Graph'){$('#history').hidden=false;rail.append($('#history'))}
}
function starterValue(){
    const id=nodeBy('value')?.params.setting;
    return p.settings.find(s=>s.id===id&&s.kind==='number')
}
function isStarter(){
    return p.mode!=='source'&&graph().nodes.length===6&&Object.entries(catalog.layout).every(([key,c])=>nodeBy(key)?.type===c.type)
        &&graph().edges.every(e=>catalog.layout[e.from].ports['out/'+e.out]&&catalog.layout[e.to].ports['in/'+e.in])&&starterValue()
}
function badge(info){
    const icon=el('span','badgeIcon');icon.style.color=info.color;
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg'),path=document.createElementNS(svg.namespaceURI,'path');
    path.setAttribute('d',info.icon);path.setAttribute('fill','none');path.setAttribute('stroke','currentColor');
    path.setAttribute('stroke-width','1.6');svg.setAttribute('viewBox','0 0 18 18');svg.append(path);icon.append(svg);
    return icon;
}
function recipeScreen(){
    const layout=catalog.layout,starting=starterValue(),group=nodeBy('racers').params;
    const link=()=>graph().edges.find(e=>e.to==='set'&&e.in==='amount');
    if(!Object.hasOwn(layout,selected))selected='value';
    const desk=el('div','recipeGrid'),board=el('div','board'),side=el('aside','inspector');
    main.append(desk);desk.append(board,side);
    const tools=el('div','graphbar'),stage=el('div','stageRecipe'),plane=el('div','recipePlane'),legend=el('div','legend'),checks=el('div','checks');
    board.append(tools,stage,legend,checks);stage.append(plane);
    const pct=el('small'),history=$('#history'),counts=el('small','counts');
    history.hidden=false;
    tools.append(el('strong','','Main graph'),counts,history,btn('Fit',fit),btn('−',()=>scale(z/1.15)),pct,btn('+',()=>scale(z*1.15)));
    for(const [t,k] of [['▶  Flow','exec'],['◆  Condition','bool'],['●  Racer','racer'],['●  Number','number']]){
        let label=el('span','',t);label.style.color=k==='number'?'#ffbf39':colors[k];legend.append(label)
    }
    let x=0,y=0,z=1,automatic=true;
    function apply(){plane.style.transform='translate('+x+'px,'+y+'px) scale('+z+')';pct.textContent=Math.round(z*100)+'%'}
    function fit(){
        const w=Math.max(...graph().nodes.map(n=>n.x+248)),h=Math.max(...graph().nodes.map(n=>n.y+160));
        z=Math.min(1.65,stage.clientWidth/w,stage.clientHeight/h);x=(stage.clientWidth-w*z)/2;y=(stage.clientHeight-h*z)/2;apply();automatic=true;
    }
    function scale(v){
        const nz=Math.min(2.5,Math.max(.1,v)),cx=stage.clientWidth/2,cy=stage.clientHeight/2;
        x=cx-(cx-x)*nz/z;y=cy-(cy-y)*nz/z;z=nz;apply();automatic=false;
    }
    stage.onwheel=e=>{if(innerWidth<1000&&!e.ctrlKey)return;e.preventDefault();scale(z*(e.deltaY>0?.92:1.08))};
    studioObserver=new ResizeObserver(()=>{if(automatic)fit()});studioObserver.observe(stage);
    function drag(e,n,box){
        if(e.button!==0)return;
        e.stopPropagation();const a=e.clientX,b=e.clientY,ox=n?n.x:x,oy=n?n.y:y;
        stage.setPointerCapture(e.pointerId);
        let moved=false;
        stage.onpointermove=ev=>{
            if(!moved&&Math.hypot(ev.clientX-a,ev.clientY-b)<4)return;
            if(!moved&&n)mark();moved=true;
            if(n){
                n.x=Math.max(12,Math.round(ox+(ev.clientX-a)/z));n.y=Math.max(12,Math.round(oy+(ev.clientY-b)/z));
                box.style.left=n.x+'px';box.style.top=n.y+'px';paths()
            }else{x=ox+ev.clientX-a;y=oy+ev.clientY-b;apply();automatic=false}
        };
        stage.onpointerup=stage.onpointercancel=()=>{
            stage.onpointermove=stage.onpointerup=stage.onpointercancel=null;
            if(n){if(moved)changed();selected=n.id;redraw();inspect()}
        }
    }
    stage.onpointerdown=e=>drag(e);
    const reset=$('#resetLayout');reset.hidden=false;
    reset.onclick=()=>{mark();for(const n of graph().nodes){n.x=layout[n.id].x;n.y=layout[n.id].y}changed();redraw();fit()};
    function paths(){
        const svg=plane.querySelector('svg.wires');svg.replaceChildren();
        for(const edge of graph().edges){
            const a=nodeBy(edge.from),b=nodeBy(edge.to);
            const [ax,ay]=layout[a.id].ports['out/'+edge.out],[bx,by]=layout[b.id].ports['in/'+edge.in];
            const x1=a.x+ax,y1=a.y+ay,x2=b.x+bx,y2=b.y+by,vert=ay===136;
            const dx=vert?0:Math.max(30,Math.abs(x2-x1)/2),dy=vert?Math.max(30,Math.abs(y2-y1)/2):0;
            const wire=document.createElementNS(svg.namespaceURI,'path');
            wire.setAttribute('d','M'+x1+' '+y1+' C'+(x1+dx)+' '+(y1+dy)+' '+(x2-dx)+' '+(y2-dy)+' '+x2+' '+y2);
            wire.setAttribute('stroke',edge.out==='value'?layout[a.id].color:edge.out==='racer'?'#89b9ff':'#fff1bc');
            wire.oncontextmenu=e=>{e.preventDefault();mark();graph().edges=graph().edges.filter(w=>w!==edge);changed();redraw();inspect()};
            svg.append(wire);
        }
    }
    function changeWire(to,input,from,output){
        mark();graph().edges=graph().edges.filter(e=>!(e.to===to&&e.in===input));
        if(from)graph().edges.push({from,out:output,to,in:input});
        pending=null;selected=from||to;changed();redraw();inspect();
    }
    function redraw(){
        const rail=$('#outline');rail.replaceChildren(el('h3','','GRAPH OUTLINE'));
        const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('class','wires');plane.replaceChildren(svg);
        for(const [key,info] of Object.entries(layout)){
            const n=nodeBy(key),item=btn('',()=>{selected=key;redraw();inspect()},key===selected?'chosen':'');
            item.append(badge(info),el('span','',info.title));rail.append(item);
            const tile=el('div','recipeNode'+(key===selected?' chosen':''));
            tile.style.left=n.x+'px';tile.style.top=n.y+'px';
            const top=add(el('div','recipeHeader'),badge(info),el('strong','',info.title));top.style.background=info.tint;
            const content=el('div','detail');
            if(key==='value')content.append(el('b','amount',starting.default),el('div','','Default'),el('div','','Player setting  ·  '+starting.min+' – '+starting.max));
            else if(key==='set')content.append(el('strong','teal',link()?starting.default+' bananas':'Connect amount'),el('div','','Per selected racer'));
            else if(key==='racers')content.append(el('strong','blue',group.filter),el('div','','Up to '+group.limit+' racers'));
            else content.textContent=info.hint;
            tile.append(top,content);tile.onpointerdown=e=>drag(e,n,tile);
            for(const [port,[px,py]] of Object.entries(info.ports)){
                const [io,name]=port.split('/'),kind=defs[n.type][io==='out'?'outputs':'inputs'][name];
                const b=btn('',()=>{
                    if(io==='out'){pending={key,name,kind};status('Choose the matching '+kind+' input');return}
                    if(!pending||pending.kind!==kind)return status('Choose a '+kind+' output first');
                    const match={ 'guard/in':'event/next','guard/condition':'race/value','racers/in':'guard/true','set/in':'racers/body','set/racer':'racers/racer','set/amount':'value/value'};
                    if(match[key+'/'+name]!==pending.key+'/'+pending.name)return status('Switch to all ports to change the recipe structure.');
                    changeWire(key,name,pending.key,pending.name);
                },'socket '+kind+(py===0||py===136?' down':''));
                b.style.left=px+'px';b.style.top=py+'px';b.title=io+' · '+name+' · '+kind;b.onpointerdown=e=>e.stopPropagation();tile.append(b);
            }
            plane.append(tile);
        }
        paths();counts.textContent='6 nodes / '+graph().edges.length+' wires';
        const valid=graph().edges.length===6&&link();
        checks.replaceChildren(btn(valid?'✓   Recipe checks passed':'⚠   Check recipe connections',validate,valid?'teal':'warn'),
            btn(link()?'Disconnect amount':'Reconnect amount',()=>changeWire('set','amount',link()?null:'value','value')));
    }
    function inspect(){
        const info=layout[selected];side.replaceChildren();
        const header=el('div','between');header.append(el('strong','racing','Inspector'),el('small','tag','Race setup'));
        const label=add(el('div','nodeLabel'),badge(info),el('b','',info.title));
        side.append(header,label,el('p','',info.help),el('hr'));
        const count=el('strong','count',starting.default);
        side.append(add(el('div','between'),el('b','',starting.name),count));
        const range=el('input');range.type='range';range.setAttribute('aria-label',starting.name);range.min=starting.min;range.max=starting.max;range.step=1;range.value=starting.default;
        let moving=false;range.oninput=()=>{if(!moving)mark();moving=true;starting.default=+range.value;count.textContent=range.value;changed();redraw();describe()};
        range.onchange=()=>moving=false;
        side.append(range,add(el('div','between'),el('small','',starting.min),el('small','',starting.max)));
        field(side,'Apply to',group.filter,v=>{set(group,'filter',v);redraw();describe()},'text',defs.racers.params.filter.choices);
        side.append(el('hr'));field(side,'Mod name',p.metadata.name,v=>set(p.metadata,'name',v));
        field(side,'Author',p.metadata.authors.join(', '),v=>set(p.metadata,'authors',v.split(',').map(x=>x.trim())));
        const summary=el('p');
        function describe(){summary.textContent=link()&&graph().edges.length===6?group.filter+' start eligible races with '+starting.default+' bananas.':'Reconnect the missing wires to complete the recipe.'}
        side.append(el('small','mono',p.metadata.id),el('hr'),el('h3','','WHAT THIS DOES'),summary,btn('All ports and parameters →',()=>{fullGraph=true;show('Graph')}));
        describe();
    }
    redraw();inspect();fit()
}
const art={id:'my-art-pack',rules:[],kind:'sprite',query:'balloon'};
function assetScreen(){
    const page=el('div','page pack'),list=el('div','targets'),detail=el('div','card'),picker=el('div','card'),columns=el('div','assetcolumns'),tray=el('div','card');
    const viewer=btn('View models',()=>window.open('/viewer','_blank','noopener'));
    page.append(add(el('div','between card'),el('strong','racing','Asset Studio'),viewer,btn('Export sculpted pack',()=>run(true,true),'gold')),columns,tray);
    columns.append(picker,detail);main.append(page);
    const chosen=el('div','teal'),q=el('input');q.value=art.query;q.placeholder='Search targets…';q.oninput=()=>{art.query=q.value;fill()};
    const pretty=k=>k.replace(/^ASSET_(OBJECTMODEL_|SPRITE_(OBJECTS_)?)/,'').replace('BALLOON','BALLOON ').replace('MISSLE','MISSILE').replaceAll('_',' ').toLowerCase();
    picker.append(el('h2','','1   Choose the original'),el('p','',Object.keys(catalog.assets).length+' targets  ·  Offline Modern'));
    for(const [kind,label] of [['sprite','2D billboards'],['model','3D models']])
        picker.append(btn(label,()=>{art.kind=kind;art.query='';show('Assets')},art.kind===kind?'gold':''));
    picker.append(q,list);
    function fill(){
        const keys=Object.keys(catalog.assets).filter(k=>catalog.assets[k]===art.kind&&(k+pretty(k)).toLowerCase().replaceAll(/[_ ]/g,'').includes(art.query.toLowerCase().replaceAll(/[_ ]/g,'')));
        if(!keys.includes(art.source))art.source=keys[0];
        chosen.textContent=art.source||'Choose a matching target';
        list.replaceChildren(...keys.map(key=>btn(pretty(key),()=>{art.source=key;fill()},key===art.source?'chosen':'')));
    }
    fill();
    detail.append(el('h2','','2   Choose the replacement'),chosen);
    const inputs={};let grid=el('div','assetfields');detail.append(grid);
    for(let [key,label,value] of [['course','Course ID · blank for all',''],['position','Sprite anchor · X, Y, Z',''],['slot','PNG tile or material slot','0'],['scale','GLB scale','1'],['pivot','GLB pivot · X, Y, Z','0,0,0']]){
        const item=el('div');inputs[key]=field(item,label,value,()=>{});grid.append(item)
    }
    inputs.position.disabled=art.kind==='model';
    detail.append(el('p','','PNG keeps the original UVs. GLB replaces the whole draw. Choose up to three models, nearest first.'));
    const coords=v=>{const parts=v.split(',').map(s=>s.trim());if(parts.length!==3||parts.some(x=>!x||!Number.isFinite(+x)))throw Error('Enter three coordinates');return parts.map(Number)};
    for(const kind of ['png','glb']){
        const file=el('input');file.type='file';file.accept='.'+kind;file.hidden=true;file.multiple=kind==='glb';
        file.onchange=()=>{
            try{
                if(!art.source)throw Error('Choose a matching target');
                let r={source:art.source,kind,course:inputs.course.value.trim()?Number(inputs.course.value):-1,files:[...file.files]};
                if(!r.files.length)return;
                if(r.files.length>3)throw Error('Choose up to three levels of detail');
                if(kind==='png')r.slot=Number(inputs.slot.value);
                else {r.scale=Number(inputs.scale.value);r.pivot=coords(inputs.pivot.value)}
                if(inputs.position.value)r.position=coords(inputs.position.value);
                art.rules.push(r);render()
            }catch(e){fail(e)}finally{file.value=''}
        };
        detail.append(file,btn(kind==='png'?'+ PNG repaint':'+ GLB model',()=>file.click(),kind==='glb'?'gold':''));
    }
    const result=el('p','teal');
    function render(){
        const bar=el('div','row'),name=el('input');name.value=art.id;name.setAttribute('aria-label','Pack ID');name.oninput=()=>art.id=name.value;
        bar.append(el('h2','','3   Pack'),name,btn('Check pack',()=>run(false,false)),btn('Export .dkrassets',()=>run(false,true),'gold'));
        result.textContent='';
        tray.replaceChildren(bar);
        for(const r of art.rules)tray.append(add(el('div','between'),el('span','',pretty(r.source)+'  ·  '+r.files.map(f=>f.name).join(' / ')),btn('Remove',()=>{art.rules=art.rules.filter(v=>v!==r);render()})));
        tray.append(result,el('p','','Export the queue before closing. Project saves exclude artwork. Place the pack in mods/visual-assets and restart the game. Packs are independent of the .NRM toggle.'));
    }
    async function run(preset,downloadPack){
        const encode=file=>new Promise((resolve,reject)=>{let reader=new FileReader;reader.onerror=()=>reject(reader.error);reader.onload=()=>resolve(reader.result.split(',')[1]);reader.readAsDataURL(file)});
        if(!preset&&art.rules.flatMap(r=>r.files).reduce((n,f)=>n+f.size,0)>134217728)throw Error('Artwork exceeds 128 MiB');
        const request=preset?{preset:'sculpted'}:{id:art.id,rules:await Promise.all(art.rules.map(async r=>({...r,files:await Promise.all(r.files.map(encode))})))};
        const report=await api('art',{...request,export:downloadPack});
        if(downloadPack)download(report.name,fromB64(report));
        result.textContent='SDK inspection passed  ·  '+report.rules.length+' replacements  ·  '+report.textures.length+' textures  ·  '+Math.ceil(report.bytes/1024)+' KiB';
        status(result.textContent)
    }
    render()
}
