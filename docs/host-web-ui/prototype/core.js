// The same shell hosts both menus. This adapter simulates a running core.
export function startSession(ui,profile,config,helpers){
 const {$,esc,row,select,icon,toast,exit}=helpers
 const item=profile.list.find(c=>c.name===config)
 const values={...(item?.values||profile.base)}
 const active={...values}
 const mounted={...ui.demo.mounted}
 let page='F1',target='',pending=false
 const value=(label,source=values)=>{
  const field=ui.fields[label]
  return source[field.key]??field.default
 }
 const button=(op,text,arg='',css='')=>`<button data-core="${op}" data-arg="${esc(arg)}" class="${css}">${esc(text)}</button>`
 const slots=()=>Object.keys(ui.slots).filter(s=>{
  const i=ui.home.count_slots.indexOf(s)
  return i<0||i<Number(value(ui.home.count_setting,active))
 })
 const reset=()=>button('reset',ui.actions[0],'','primary')
 function home(){
  return `<div class="layout"><div class="panel pad">
   <div class="label">Media slots</div>
   ${slots().map(s=>`<div class="slot"><b>${esc(s)}</b><span>${mounted[s]?esc(mounted[s]):'<small>Empty</small>'}</span>
   ${mounted[s]?button('eject','Eject',s):button('pick','Mount',s)}</div>`).join('')}
   </div><aside class="expanded">
   <div class="pic">${icon(ui.filename)}</div>
   <section><div class="label">Machine</div>
   ${ui.home.summary.map(label=>row(esc(label),esc(value(label,active)))).join('')}
   ${button('page','Machine settings →','F5','plain')}
   </section></aside></div>`
 }
 function library(){
  return `<div class="panel pad"><div class="label">/SD/ · Sample images</div>
  ${ui.demo.library.map(file=>{
   const available=slots().filter(s=>file.endsWith(ui.slots[s])&&(!target||target===s))
   if(!available.length)return ''
   return row(esc(file),`<div class="tools">${available.map(s=>button('mount','Mount '+s,s+'|'+file)).join('')}</div>`)
  }).join('')}</div>`
 }
 function machine(){
  return `<div class="groups">${Object.entries(ui.groups).map(([group,names])=>`<section class="panel"><div class="label">${esc(group)}</div>
   ${names.map(name=>{
    const f=ui.fields[name]
    return row(esc(name)+(f.reset?'<small>After reset</small>':''),select('setting-'+Object.keys(ui.fields).indexOf(name),f.choices,value(name),esc(name)))
   }).join('')}</section>`).join('')}</div>`
 }
 function draw(){
  $('#host').textContent=ui.title+' · Running'
  $('nav').innerHTML=Object.entries(ui.pages).map(([k,v])=>`<button data-core="page" data-arg="${k}" class="${page===k?'active':''}"><kbd>${k}</kbd>${esc(k==='F5'?ui.title:v)}</button>`).join('')
  const screens={
   F1:home,F3:library,F5:machine,
   F7:()=>`<section class="panel"><h2>Session</h2>${row('Launch config',esc(config||'No config'))}<p>Changes apply to this session. Edit saved configs in the host’s F7 menu.</p>${button('page','Back to session','F1')}</section>`,
   F8:()=>`<section class="panel"><h2>System</h2><p>Returning ends this session and discards unsaved settings.</p>${button('exit','Return to host menu','','primary')}</section>`
  }
  $('main').innerHTML=`<div class="heading"><div><h1>${esc(page==='F1'?ui.title:ui.pages[page])}</h1>
   <small class="ready">Running · ${esc(config||'No config')} · Local simulation</small></div>
   <div class="tools">${page==='F1'||page==='F5'?reset():''}${page!=='F8'?button('exit','Return to host menu'):''}</div></div>
   ${pending?'<p role="status">Reset to apply the new machine settings.</p>':''}${screens[page]()}`
 }
 function command(op,arg){
  if(op==='exit'){exit();return}
  if(op==='page'){page=arg;target=''}
  if(op==='pick'){target=arg;page='F3'}
  if(op==='eject')delete mounted[arg]
  if(op==='mount'){
   const [slot,file]=arg.split('|')
   mounted[slot]=file
   page='F1';target=''
  }
  if(op==='reset'){Object.assign(active,values);pending=false;page='F1';toast('Machine reset · Simulation')}
  draw()
 }
 draw()
 return {command,change(el){
  const field=Object.values(ui.fields)[Number(el.id.slice(8))]
  if(!field)return
  values[field.key]=el.value
  if(!field.reset)active[field.key]=el.value
  pending=Object.keys(ui.fields).some(name=>value(name)!==value(name,active))
  draw()
  document.getElementById(el.id)?.focus()
 }}
}
