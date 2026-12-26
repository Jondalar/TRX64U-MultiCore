import {startSession} from './core.js'
const example=await fetch('data/core.json').then(r=>r.json())
let session
const $=s=>document.querySelector(s)
const data=await fetch('data/registry.json').then(r=>r.json())
const esc=v=>String(v).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('"','&quot;')
const pages={F1:'Boot Menu',F3:'Files',F5:'Download',F7:'Edit Menu',F8:'System'}
const registry=new Map(data.cores.map(c=>[c.name,c]))
let expanded=false
const key='t360-preview-v1'
const initial=()=>({
 menu:data.menu.map(([name,title])=>({name,title})),default:data.menu[0][0],
 files:data.menu.map(([name])=>name),boot:'Menu',video:'Auto',audio:'HDMI',network:'DHCP',profiles:{'amiga1200.cor':{
 base:defaults('amiga1200.cor'),auto:'Desktop',list:['Desktop','Games'].map(name=>({name,values:defaults('amiga1200.cor')}))
 }}
})
let state=JSON.parse(localStorage.getItem(key))||null
let tab='F1',selected=null,search='',filter='All',drive='SD',timer
const blobs=new Map()
function save(){
 if(location.search)return
 const stored=structuredClone(state)
 stored.files=stored.files.filter(n=>!blobs.has(n))
 stored.menu=stored.menu.filter(c=>!blobs.has(c.name))
 for(const n of blobs.keys())delete stored.profiles[n]
 if(blobs.has(stored.default)){stored.default=null;stored.boot='Menu'}
 if(blobs.has(stored.last)){delete stored.last;delete stored.lastConfig}
 localStorage.setItem(key,JSON.stringify(stored))
}
const core=n=>registry.get(n)
const entry=n=>state.menu.find(c=>c.name===n)
const title=n=>entry(n)?.title||core(n)?.title||n
const installed=n=>state.files.includes(n)
const size=n=>(n/1048576).toFixed(2)+' MB'
const icons=new Map()
for(const c of data.cores){
 if(!c.icon)continue
 const bytes=atob(c.icon),canvas=document.createElement('canvas')
 canvas.width=canvas.height=32
 const ctx=canvas.getContext('2d'),img=ctx.createImageData(32,32)
 for(let i=0;i<1024;i++){
  const p=bytes.charCodeAt(2*i)+256*bytes.charCodeAt(2*i+1)
  img.data.set([(p>>11)*255/31,((p>>5)&63)*255/63,(p&31)*255/31,255],4*i)
 }
 ctx.putImageData(img,0,0)
 icons.set(c.name,canvas.toDataURL())
}
const icon=n=>icons.has(n)?`<img alt="" src="${icons.get(n)}">`
:'<span class="tag">COR</span>'
const btn=(a,label,n='',cls='',disabled=false)=>`<button data-a="${a}" data-n="${esc(n)}" class="${cls}" ${disabled?'disabled':''}>${label}</button>`
const select=(id,opts,val,label)=>`<select aria-label="${label}" id="${id}">${opts.map(x=>`<option ${x===val?'selected':''}>${esc(x)}</option>`).join('')}</select>`
const row=(label,value)=>`<div class="row"><span>${label}</span>${value}</div>`
const dialog=$('dialog')
const fields=await fetch('data/settings.json').then(r=>r.json())
const defaults=n=>Object.fromEntries((fields[n]||[]).filter(f=>f.when!=='secret').map(f=>[f.key,f.values[f.default]??'']))
function profiles(n){
 state.profiles??={}
 return state.profiles[n]??={base:defaults(n),list:[],auto:''}
}
function configButton(n){
 const p=profiles(n)
 const label=p.auto|| (p.list.length?p.list.length+' saved':fields[n]?.length?'Settings':'No config')
 if(tab==='F1'){
  if(!p.list.length)return '<small>No config</small>'
  return btn('configs',esc(p.auto||'No config')+' ▾',n,'cfg')
 }
 return btn('configs',esc(label),n,'cfg')
}
function manage(n){
 selected=n
 render()
 const p=profiles(n)
 dialog.className='manager'
 if(tab==='F1'){
  dialog.innerHTML=`<h2>Start ${esc(title(n))} with</h2>
  ${[{name:''},...p.list].map(({name},i)=>row(esc(name||'No config')+(name===p.auto?' <span class="tag">Auto</span>':''),btn('once','▶ Start',i,'start'))).join('')}
  <div class="tools">${btn('close','Cancel')}</div>`
  dialog.showModal()
  return
 }
 dialog.innerHTML=`<h2>${esc(title(n))}</h2><p>Core settings apply when you start without a config.</p>
 ${row('Core settings',btn('base','Edit settings',n,'start',!fields[n]?.length))}
 ${!fields[n]?.length?'<p class="meta">No editable settings in this package descriptor.</p>':''}
 <div class="row"><span class="label">Configs · ${p.list.length} / 64</span>${btn('newcfg','+ New config',n,'start',p.list.length>=64)}</div>
 ${[{name:''},...p.list].map(({name},i)=>`<div class="row"><strong>${esc(name||'No config')}</strong>
 <div class="tools">${btn('auto',name===p.auto?'✓ Auto':'Set auto',i,'start',name===p.auto)}
 ${i?btn('editcfg','Edit',i,'start')+btn('delcfg','Delete',i,'start warn'):''}
 </div></div>`).join('')}
 <p class="meta">The boot menu uses the auto config unless you choose another for one start.</p>
 <div class="tools">${btn('close','Done')}</div>`
 dialog.showModal()
}
function editConfig(n,index){
 const p=profiles(n),item=p.list[index],base=index===-2
 const values=item?.values||p.base
 const defs=(fields[n]||[]).filter(f=>f.when!=='secret')
 dialog.className='manager'
 dialog.innerHTML=`<form><h2>${base?'Core settings':item?'Edit config':'New config'} · ${esc(title(n))}</h2>
 ${base?'':`<label class="row">Config name<input required maxlength="32" id="cfgname" value="${esc(item?.name||'')}"></label>
 <label><input type="checkbox" id="auto" ${item?.name===p.auto?'checked':''}> Use as auto config</label>`}
 <p class="meta">Package options · Local simulation</p>
 ${defs.length>10?'<input type="search" placeholder="Find a setting" aria-label="Find a setting" id="findField">':''}
 <div class="fields">${defs.map((f,i)=>{
 const v=values[f.key]??'',label=f.label||f.key
 const opts=[...new Set(f.values.filter(x=>x!=='-'))]
 const control=f.pick||f.show_state||f.lock_state?'<small>Requires running core</small>':f.when==='text'||f.file||f.folder?`<input id="f${i}" value="${esc(v)}">`:select('f'+i,opts,v,esc(label))
 return `<label class="row"><span>${esc(label)}${f.when==='reset'?'<small>After reset</small>':''}</span>${control}</label>`
 }).join('')}</div>
 <div class="tools"><button type="button" data-a="backcfg">Cancel</button><button class="primary">Save</button></div></form>`
 dialog.querySelector('form').onsubmit=e=>{
  e.preventDefault()
  const name=$('#cfgname')?.value
  if(!base&&(!name.trim()||name.startsWith('.')||name.endsWith(' ')||/[\\/:*?"<>|]/.test(name)||p.list.some((x,i)=>i!==index&&x.name.toLowerCase()===name.toLowerCase()))){
   $('#cfgname').setCustomValidity('Choose a unique file name without path characters, a leading dot or trailing spaces.')
   $('#cfgname').reportValidity();return
  }
  const next={...values}
  defs.forEach((f,i)=>{const el=$('#f'+i);if(el)next[f.key]=el.value})
  if(base)p.base=next
  else{
   if($('#auto').checked)p.auto=name
   else if(p.auto===item?.name)p.auto=''
   p.list[item?index:p.list.length]={name,values:next}
  }
  save();manage(n)
 }
}
function configAction(a,id){
 const n=selected,p=profiles(n),i=Number(id)-1,item=p.list[i]
 switch(a){
 case 'base':return editConfig(n,-2)
 case 'newcfg':return editConfig(n,-1)
 case 'editcfg':return editConfig(n,i)
 case 'auto':p.auto=item?.name||'';save();break
 case 'once':dialog.close();return action('start',n,item?.name||'')
 case 'delcfg':
  return modal('Delete '+item.name+'?','<p>Remove this saved config from the demo?</p>','Delete',()=>{
   if(item.name===p.auto)p.auto=''
   p.list.splice(i,1);save();manage(n)
  })
 }
 manage(n)
}
dialog.addEventListener('close',()=>{if(!dialog.open)dialog.className=''})
dialog.addEventListener('input',e=>{
 if(e.target.id==='cfgname')e.target.setCustomValidity('')
 if(e.target.id==='findField')for(const el of dialog.querySelectorAll('.fields label'))el.hidden=!el.firstElementChild.textContent.toLowerCase().includes(e.target.value.toLowerCase())
})

// Pointer capture also works on touch screens. Commit only on release.
function attachSort(){
 let drag
 function clear(){
  document.querySelectorAll('.moving,.before,.after').forEach(r=>r.classList.remove('moving','before','after'))
  drag=null
 }
 document.addEventListener('pointerdown',e=>{
  const handle=e.target.closest('.grip')
  if(!handle||e.button!==0||drag)return
  handle.setPointerCapture(e.pointerId)
  drag={id:e.pointerId,source:handle.closest('tr')}
  drag.source.classList.add('moving')
 })
 document.addEventListener('pointermove',e=>{
  if(!drag||drag.id!==e.pointerId)return
  const target=document.elementFromPoint(e.clientX,e.clientY)?.closest('tr[data-id]')
  drag.target?.classList.remove('before','after')
  drag.target=null
  if(e.clientY<45||e.clientY>innerHeight-45)window.scrollBy(0,e.clientY<45?-24:24)
  if(!target||target===drag.source)return
  drag.target=target
  const box=target.getBoundingClientRect()
  drag.after=e.clientY>=box.top+box.height/2
  target.classList.add(drag.after?'after':'before')
 })
 document.addEventListener('pointerup',e=>{
  if(!drag||e.pointerId!==drag.id)return
  const {source,target,after}=drag
  clear()
  if(!target)return
  const list=state.menu
  const [moved]=list.splice(list.indexOf(entry(source.dataset.id)),1)
  list.splice(list.indexOf(entry(target.dataset.id))+Number(after),0,moved)
  selected=moved.name
  change('Moved to position '+(list.indexOf(moved)+1))
 })
 document.addEventListener('pointercancel',clear)
 document.addEventListener('keydown',e=>{if(e.key==='Escape')clear()})
}
attachSort()

function modal(heading,body,ok,done){
 dialog.innerHTML=`<form><h2>${esc(heading)}</h2>${body}<div class="tools"><button type="button" data-a="close">Cancel</button><button class="primary">${ok}</button></div></form>`
 dialog.querySelector('form').onsubmit=e=>{e.preventDefault();dialog.close();done()}
 dialog.showModal()
}
function toast(text){
 clearTimeout(timer);$('#toast').textContent=text
 timer=setTimeout(()=>$('#toast').textContent='',3200)
}
function change(text){save();render();toast(text)}
function go(t,n){
 if(!n&&['F1','F7'].includes(tab)&&['F1','F7'].includes(t))n=selected
 tab=t;search='';filter='All';selected=n||state.default||state.menu[0]?.name
 render();window.scrollTo(0,0)
}
function editor(n){
 const index=state.menu.indexOf(entry(n))
 return `<div class="tools">${btn('rename','Rename',n)}${btn('up','↑ Up',n,'',index<=0)}${btn('down','↓ Down',n,'',index===state.menu.length-1)}</div>
 <div class="tools">${btn('default',state.default===n?'Clear default':'Set as default',n)}${btn('remove','Remove',n,'warn')}</div>`
}
const roms=await fetch('data/roms.json').then(r=>r.json())
function requirements(c){
 const rules=roms[c.name]
 if(!rules)return '<p>Requirements unknown</p>'
 if(typeof rules==='string')return `<p>${esc(rules)}</p>`
 if(!rules.length)return '<p>No system ROM required.</p>'
 const required=rules.filter(r=>r.required)
 const optional=rules.filter(r=>!r.required&&!r.into&&!r.set)
 const sets=rules.filter(r=>r.set)
 const line=r=>{
  const parts=rules.filter(x=>x.into===rules.indexOf(r)+1)
  const sizes=r.sizes.map(s=>s%1024?s+' B':s/1024+' KiB').join(' or ')
  return `<div class="rom"><b>${esc(r.role)}</b> <small>${sizes}</small>
  <code>${esc(r.names[0])}</code>
  ${r.names.length>1?`<details><summary>Other filenames (${r.names.length-1})</summary>${r.names.slice(1).map(x=>'<code>'+esc(x)+'</code>').join('')}</details>`:''}
  ${parts.length?`<details><summary>Or supply all ${parts.length} parts</summary>${parts.map(line).join('')}</details>`:''}</div>`
 }
 const variants=Array.from({length:8},(_,i)=>sets.filter(r=>r.set&(1<<i))).filter(group=>group.length)
 return `<code>/SD/cores/${esc(c.id)}/roms/</code>
 ${required.map(line).join('')}
 ${variants.length?`<p>Choose one complete set.</p>${variants.map((group,i)=>`<details><summary>Set ${i+1} · ${esc(group.map(x=>x.role).join(', '))}</summary>${group.map(line).join('')}</details>`).join('')}`:''}
 ${!required.length&&!sets.length?'<p>No required files listed.</p>':''}
 ${optional.length?`<details><summary>Optional ROMs (${optional.length})</summary>${optional.map(line).join('')}</details>`:''}`
}
function coreDetails(n){
 const c=core(n)
 if(!c)return '<section class="info"><div class="label">Local file</div><p>No matching registry entry.</p></section>'
 return `<section class="info"><div class="label">Registry listing</div>
 ${row('Registry',esc(c.registry))}${row('Maintainer',esc(c.maintainer))}
 ${row('Version',esc(c.version)+' · '+size(c.size))}
 ${row('State',esc(c.state))}
 </section><section class="info"><div class="label">ROM requirements</div>${requirements(c)}</section>`
}

function menuView(){
 const edit=tab==='F7'
 const list=state.menu.filter(c=>c.title.toLowerCase().includes(search.toLowerCase()))
 if(!list.some(c=>c.name===selected))selected=list[0]?.name
 const n=selected
 const rows=list.map(c=>{
 const id=c.name
 return `<tr data-id="${esc(id)}" tabindex="0" class="${id===n?'selected':''}">
 <td class="order">${edit?'<span class="grip" title="Drag to reorder">⠿</span>':''}<small class="optional">${String(state.menu.indexOf(c)+1).padStart(2,'0')}</small></td>
 <td><div class="machine">${icon(id)}${esc(c.title)}${id===state.default?'<span class="tag">Default</span>':''}</div></td>
 <td>${configButton(id)}</td><td class="meta optional">${core(id)?.version||'—'}</td>
 <td class="optional statuscell"><span class="ready">Ready</span></td>
 <td>${edit?btn('up','↑',id,'start',state.menu[0]===c)+btn('down','↓',id,'start',state.menu.at(-1)===c):btn('start','▶ Start',id,'start')}</td></tr>`
 }).join('')
 return `<div class="layout"><div class="panel"><table><thead><tr><th>#</th><th>Machine</th><th>Config</th><th class="optional">Registry</th><th class="optional">Status</th><th>Action</th></tr></thead><tbody>${rows}</tbody></table>
 ${!n?'<section>No machines found. Use F5 to install a core.</section>':''}</div>
 ${n?`<aside class="${expanded?'expanded':''}">${btn('expand',(expanded?'− ':'+ ')+esc(title(n))+' · Details','','mobile-detail')}<div class="pic">${icon(n)}</div><section>
 <div class="label">Selected machine</div><h2>${esc(title(n))}</h2><div class="meta">/SD/cores/${esc(n)}</div>
 ${row('Configs',configButton(n))}
 ${edit?editor(n):btn('start','▶ Start machine',n,'primary')}</section>
 ${edit?'':coreDetails(n)}
 <section><div class="label">Power on</div>${row('Boot mode',edit?select('boot',['Menu','Auto','Last'],state.boot,'Boot mode'):state.boot)}
 <div class="meta">${state.boot==='Menu'?'Show the boot menu':state.boot==='Last'?'Start the last machine':state.default?'Start '+esc(title(state.default)):'No default selected'}</div></section></aside>`:''}</div>`
}
function downloads(){
 const items=data.cores.filter(c=>(c.title+' '+c.id+' '+c.maintainer).toLowerCase().includes(search.toLowerCase())&&(filter==='All'||(filter==='Installed'?installed(c.name):filter==='Available'?!installed(c.name):c.state===filter)))
 return `<div class="panel"><table><thead><tr><th>Machine</th><th>Version</th><th class="optional">State</th><th class="optional">Size</th><th class="optional">Maintainer</th><th>Action</th></tr></thead><tbody>${items.map(c=>`<tr><td><button class="machine inspect" data-a="info" data-n="${esc(c.name)}">${icon(c.name)}${esc(c.title)} ⓘ</button></td><td class="meta">${c.version}</td><td class="optional">${esc(c.state)}</td><td class="meta optional">${size(c.size)}</td><td class="optional">${esc(c.maintainer)}</td><td>${installed(c.name)?entry(c.name)?btn('show','Installed ↗',c.name,'start'):btn('add','Add to menu',c.name,'start'):btn('install','Install',c.name,'start')}</td></tr>`).join('')}</tbody></table>${items.length?'':'<section>No matching cores.</section>'}</div>`
}
function files(){
 const names=drive==='SD'?state.files:drive==='Flash'?['boot.cfg','trx/menu.cfg']:[]
 return `${drive==='SD'?'<div class="drop">Drop files into /SD/cores/ or <button data-a="upload">Choose files</button><input id="upload" type="file" multiple hidden></div>':''}
 <div class="panel"><section class="meta">/${drive}${drive==='SD'?'/cores':''}/</section>
 ${names.map(n=>`<div class="row pad"><span>${esc(n)}</span><div class="tools">${blobs.has(n)||drive==='Flash'?btn('get','Download',n,'start'):''}${entry(n)?btn('show','Boot menu ↗',n,'start'):n.endsWith('.cor')?btn('add','Add to menu',n,'start'):''}${drive==='SD'?btn('delete','Delete',n,'start warn'):''}</div></div>`).join('')||'<section>No files in this demo.</section>'}</div>`
}
function system(){
 return `<div class="panel"><section><div class="label">Host settings</div>
 ${row('Power on',select('boot',['Menu','Auto','Last'],state.boot,'Power on'))}
 ${row('HDMI output',select('video',['Auto','1080p 60 Hz','720p 50 Hz'],state.video,'Video'))}
 ${row('Audio',select('audio',['HDMI','Analogue','Muted'],state.audio,'Audio'))}
 ${row('Network',select('network',['DHCP','Off'],state.network,'Network'))}</section>
 <section><div class="label">Maintenance</div>
 ${row('MultiCore '+data.release,btn('update','Host update'))}
 ${row('Menu and settings',btn('backup','Export demo backup'))}
 ${row('Diagnostics',btn('report','Download report'))}</section></div>`
}
function render(){
 $('#host').textContent='C64 Ultimate · '+data.release
 $('nav').innerHTML=Object.entries(pages).map(([k,v])=>btn('tab',`<kbd>${k}</kbd>${v}`,k,tab===k?'active':'')).join('')
 const message={
 offline:'Host unreachable. Check power and the network, then retry.',
 token:'Access required. Request access and confirm on the board.',
 media:'SD card removed. Reinsert it, then refresh the menu.'
}[new URLSearchParams(location.search).get('state')]
 if(message){$('main').innerHTML=`<section class="panel"><h2>${message}</h2><a href="./">Return to demo →</a></section>`;return}
 const count=tab==='F5'?data.cores.length+' cores':tab==='F1'||tab==='F7'?state.menu.length+' / 256':''
 const find=['F1','F5','F7'].includes(tab)?`<input type="search" placeholder="Search machines" aria-label="Search machines" id="search" value="${esc(search)}">`:''
 const extra=tab==='F5'?select('filter',['All','Installed','Available',...new Set(data.cores.map(c=>c.state))],filter,'Filter'):tab==='F3'?select('drive',['SD','USB','Flash'],drive,'Drive'):tab==='F7'?btn('tab','+ Add core','F5','primary'):''
 $('main').innerHTML=`<div class="heading"><h1>${pages[tab]}<small>${count}</small></h1><div class="tools">${find}${extra}</div></div>`+(tab==='F3'?files():tab==='F5'?downloads():tab==='F8'?system():menuView())
}
function download(name,blob){
 const a=document.createElement('a')
 a.href=URL.createObjectURL(blob);a.download=name;a.click()
 setTimeout(()=>URL.revokeObjectURL(a.href),30000)
}
function upload(files){
 let added=0
 for(const f of files){
  if([...registry.keys(),...state.files].some(n=>n.toLowerCase()===f.name.toLowerCase()))continue
  added++
  blobs.set(f.name,f);state.files.push(f.name)
 }
 render();toast(added===files.length?'Files added for this session only':'Skipped names already in the registry or on the drive')
}
function add(n){
 if(!entry(n)&&state.menu.length<256){
  state.menu.push({name:n,title:title(n)})
  if(!installed(n))state.files.push(n)
  save();go('F1',n);toast('Added to boot menu')
  document.querySelector('tr.selected')?.scrollIntoView({block:'nearest'})
 }else toast('Menu full or already listed')
}
function action(a,n,once){
 const c=entry(n),idx=state.menu.indexOf(c)
 switch(a){
 case 'expand':expanded=!expanded;render();break
 case 'info':
  dialog.innerHTML=`<h2>${esc(core(n).title)}</h2>${coreDetails(n)}${btn('close','Done')}`
  dialog.showModal();return
 case 'configs':return manage(n)
 case 'base':case 'newcfg':case 'editcfg':case 'auto':case 'once':case 'delcfg':case 'backcfg':return configAction(a,n)
 case 'tab': go(n);break
 case 'close':dialog.close();break
 case 'reset':modal('Reset local demo?','<p>Restore the original menu and discard all changes.</p>','Reset',()=>{session=null;state=initial();blobs.clear();drive='SD';save();go('F1')});break
 case 'show':go('F1',n);$('tr.selected')?.scrollIntoView({block:'nearest'});break
 case 'start':
  const launch=()=>{
   state.last=n;state.lastConfig=once??profiles(n).auto;save()
   if(n===example.filename){
    session=startSession(example,profiles(n),state.lastConfig,{$,esc,row,select,icon,toast,
     exit:()=>{session=null;go('F1',n)}})
    window.scrollTo(0,0)
    return
   }
   dialog.innerHTML=`<div class="pic">${icon(n)}</div><section><p class="ready">Running · Simulation</p><h2>${esc(title(n))}</h2><p>Config · ${esc(state.lastConfig||'No config')}</p><p>${btn('return','F8 · Return to host menu',n,'primary')}</p></section>`
   dialog.showModal()
  }
  if(core(n))launch()
  else modal('Start '+title(n)+'?','<p>Full firmware replaces the host until you power off and on. This preview simulates the switch.</p>','Start',launch)
  break
 case 'return':dialog.close();go('F1',n);break
 case 'default':
  state.default=state.default===n?null:n;state.boot=state.default?'Auto':'Menu';change(state.default?'Default set · Auto enabled':'Menu shown at power-on');break
 case 'up':case 'down':{
  const dest=idx+(a==='up'?-1:1)
  if(state.menu[dest]){state.menu.splice(idx,1);state.menu.splice(dest,0,c);selected=n;save();render();$('tr.selected')?.scrollIntoView({block:'nearest'})}
  break}
 case 'rename':modal('Rename machine',`<input id="name" aria-label="Machine name" required maxlength="47" pattern="[^\\|]+" value="${esc(c.title)}">`,'Save',()=>{c.title=$('#name').value.trim()||c.title;search='';change('Name saved')});break
 case 'remove':case 'delete':
  modal(a==='remove'?'Remove from menu?':'Delete demo file?',`<p>${esc(title(n))}</p><p>${a==='remove'?'The file stays on the drive.':'This also removes its menu entry.'}</p>`,'Confirm',()=>{
   state.menu=state.menu.filter(x=>x.name!==n)
   if(state.default===n){state.default=null;state.boot='Menu'}
   if(a==='delete'){state.files=state.files.filter(x=>x!==n)
    if(blobs.delete(n)){
     delete state.profiles[n]
     if(state.last===n){delete state.last;delete state.lastConfig}
    }}
   change('Removed')
  });break
 case 'install':modal('Install '+title(n)+'?',`<p>${core(n).version} · ${size(core(n).size)}</p><p>Add to /SD/cores/ and the boot menu in this demo.</p>`,'Install',()=>add(n));break
 case 'add':add(n);break
 case 'upload':$('#upload').click();break
 case 'get':
  if(blobs.has(n))download(n,blobs.get(n))
  else download('demo-'+n.split('/').pop()+'.txt',new Blob(['Demo only. Not a board configuration.\n',JSON.stringify(n==='boot.cfg'?{boot:state.boot}:{menu:state.menu,default:state.default},null,2)]))
  break
 case 'backup':case 'report':download('demo-'+a+'.json',new Blob([JSON.stringify(a==='report'?{release:data.release,entries:state.menu.length,network:state.network}:state,null,2)]));break
 case 'update':modal('Host update',`<p>Installed in this demo · ${data.release}</p><p>Registry snapshot · ${data.release}</p><p>No newer host package available.</p>`,'Done',()=>{});break
 }
}
document.onclick=e=>{
 const control=e.target.closest('button[data-core]')
 if(control){session.command(control.dataset.core,control.dataset.arg);return}
 const b=e.target.closest('button[data-a]'),r=e.target.closest('tr[data-id]')
 if(b&&b.dataset.a)action(b.dataset.a,b.dataset.n)
 else if(r){selected=r.dataset.id;expanded=true;render();if(innerWidth<=980)$('aside').scrollIntoView({block:'nearest'})}
}
document.oninput=e=>{
 if(e.target.id!=='search')return
 search=e.target.value;const pos=e.target.selectionStart;render();$('#search').focus();$('#search').setSelectionRange(pos,pos)
}
document.onchange=e=>{
 if(session)return session.change(e.target)
 const {id,value}=e.target
 if(id==='upload')return upload(e.target.files)
 if(id==='drive')drive=value
 else if(id==='filter')filter=value
 else if(['boot','audio','video','network'].includes(id))state[id]=value
 else return
 save();render()
}
document.onkeydown=e=>{
 if(dialog.open){
  if(e.key==='F8'&&dialog.querySelector('[data-a=return]')){e.preventDefault();dialog.querySelector('button').click()}
  return
 }
 if(e.key in pages){e.preventDefault();if(session)session.command('page',e.key);else go(e.key);return}
 if(e.target.closest('input,select,button'))return
 const rows=[...document.querySelectorAll('tr[data-id]')]
 if(!rows.length)return
 const i=rows.findIndex(r=>r.dataset.id===selected)
 if(e.key===' '&&e.target.closest('tr')){e.preventDefault();e.target.closest('tr').click();return}
 if(e.key==='Enter'){action(tab==='F7'?'configs':'start',e.target.closest('tr')?.dataset.id||selected);return}
 if(['ArrowDown','ArrowUp'].includes(e.key)){
  e.preventDefault();const r=rows[i+(e.key==='ArrowDown'?1:-1)]
  if(r){selected=r.dataset.id;render();$('tr.selected').focus()}
 }
}
for(const type of ['dragover','dragleave','drop'])document.addEventListener(type,e=>{
 e.preventDefault()
 const zone=e.target.closest('.drop')
 if(!zone)return
 zone.classList.toggle('over',type==='dragover')
 if(type==='drop')upload(e.dataTransfer.files)
})
state??=initial()
if(new URLSearchParams(location.search).get('state')==='empty')state={...initial(),menu:[],default:null}
selected=state.default
// Files dropped into the preview never survive a reload.
state.files=state.files.filter(n=>registry.has(n)||data.menu.some(([file])=>file===n))
state.menu=state.menu.filter(c=>installed(c.name))
if(!installed(state.default))state.default=null
render()
