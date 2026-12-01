const $=id=>document.getElementById(id);
// Link S88 (L88 60883): page built from the descriptions the L88 sends
const FR={"Auswertung 1 - 16":"Mode des entrées 1 à 16","Einzeln":"individuelles","Tastaturmatrix":"matrice de clavier",
"Länge Bus 1 (RJ45-1)":"Modules sur le bus 1 (RJ45-1)","Länge Bus 2 (RJ45-2)":"Modules sur le bus 2 (RJ45-2)",
"Länge Bus 3 (6-Polig)":"Modules sur le bus 3 (6 broches)","Zykluszeit Bus 1 (RJ45-1)":"Cycle de lecture du bus 1",
"Zykluszeit Bus 2 (RJ45-2)":"Cycle de lecture du bus 2","Zykluszeit Bus 3 (6-Polig)":"Cycle de lecture du bus 3",
"Bitzeit S88":"Durée d'un bit S88","Zykluszeit 1 - 16":"Cycle de lecture des entrées 1 à 16",
"Zykluszeit Tastatur":"Cycle de lecture du clavier","Spalten Tastatur":"Colonnes du clavier","Zeilen Tastatur":"Lignes du clavier"};
const fr=s=>FR[s]||s;
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const STATE={absent:['absent','off'],settling:['mise en route','wait'],reading:['lecture des réglages','wait'],
  ready:['présent','ok'],failed:['lecture impossible','off']};
let lshown='',lidEdited=false,lLast=null;
function lmsg(id,t,ok){const m=$(id);m.textContent=t;m.className='msg '+(ok?'ok':'err');}
function lrows(chs){
  // Not redrawn while nothing changed: the user may be typing a value
  const key=JSON.stringify(chs.map(c=>[c.n,c.value,c.stored,c.low,c.high]));if(key===lshown)return;lshown=key;
  if(!chs.length){$('lrows').innerHTML='<tr><td colspan="4" class="hint">Réglages lus dans le L88 dès qu\'il est présent.</td></tr>';return;}
  $('lrows').innerHTML=chs.map(c=>{
    let input;
    if(c.type===1)input='<select id="lv'+c.n+'">'+c.choices.map((x,i)=>'<option value="'+i+'"'+(i===c.value?' selected':'')+'>'+esc(fr(x))+'</option>').join('')+'</select>';
    else input='<input id="lv'+c.n+'" type="number" min="'+c.low+'" max="'+c.high+'" value="'+c.value+'"> '+esc(c.unit||'');
    const range=c.type===2?(c.low+' à '+c.high+(c.unit?' '+c.unit:'')):'';
    const kept=c.stored!==undefined?'<span class="kept">gardé par la centrale'+(c.stored!==c.value?' ('+c.stored+')':'')+'</span>':'';
    return '<tr><td>'+esc(fr(c.label))+'<small>n° '+c.n+' · '+esc(c.label)+(range?' · '+range:'')+'</small>'+kept+'</td><td>'+input+
      '</td><td><button onclick="lset('+c.n+')">Appliquer</button></td><td id="lm'+c.n+'"></td></tr>';
  }).join('');
}
function lcontacts(list){
  const groups={};
  list.forEach(c=>{const g=c.n<1000?'Entrées du L88':('Bus '+Math.floor(c.n/1000)+', module '+(Math.floor((c.n%1000-1)/16)+1));
    (groups[g]=groups[g]||[]).push(c);});
  const names=Object.keys(groups).sort((a,b)=>Math.min(...groups[a].map(c=>c.n))-Math.min(...groups[b].map(c=>c.n)));
  $('lcontacts').innerHTML=names.length?names.map(g=>'<div class="grp">'+g+'</div><div class="contacts">'+
    groups[g].sort((a,b)=>a.n-b.n).map(c=>'<div class="c'+(c.s?' on':'')+'">'+c.n+'</div>').join('')+'</div>').join('')
    :'<p class="hint">Aucun contact vu pour l\'instant : fermez-en un.</p>';
}
function l88(s){
  const st=STATE[s.state]||[s.state,'wait'];
  $('lstate').textContent=st[0];$('lstate').className='badge'+(st[1]==='ok'?'':' '+st[1]);
  $('lident').textContent=s.uid?('UID '+s.uid+' · version '+s.version+(s.article?' · article '+s.article+' · n° de série '+s.serial:'')+
    ' · identifiant '+s.device):'recherche du L88…';
  const reading=s.state==='reading'&&s.total;
  $('lprog').hidden=!reading;
  if(reading)$('lbar').style.width=Math.round(100*s.progress/s.total)+'%';
  lrows(s.channels||[]);
  if(!lidEdited)$('lid').value=s.identifier;
  $('lidhint').textContent=s.uid?('0 : automatique ('+(parseInt(s.uid.slice(6),16))+')'+(s.deviceSeen?' · vu dans ses contacts : '+s.deviceSeen:'')):'0 à 65535';
  lcontacts(s.contacts||[]);
  $('llog').innerHTML=(s.log&&s.log.length)?s.log.map(e=>'il y a '+e.ago+' s · contact '+e.n+' : '+(e.s?'<span class="occ">occupé</span>':'<span class="free">libre</span>')+
    (e.d!==65535?' (état précédent : '+(e.d/100).toFixed(2)+' s)':'')+(e.dev!==s.device?' · appareil '+e.dev:'')).join('<br>'):'aucun';
  // Answer of the L88 to the last setting
  if(s.last&&lLast&&s.last.n===lLast){
    const m=$('lm'+lLast);
    if(m&&s.last.ok>=0){m.textContent=s.last.ok?'accepté':'refusé';m.className=s.last.ok?'ok':'err';lLast=null;}
  }
}
async function lrefresh(){try{l88(await (await fetch('/api/l88')).json());}catch(e){}}
async function lpost(body){
  const r=await fetch('/api/l88',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  const s=await r.json();if(!r.ok)throw new Error(s.error||'erreur');return s;
}
async function lset(n){
  const v=+$('lv'+n).value,m=$('lm'+n);m.textContent='…';m.className='';
  try{const s=await lpost({channel:n,value:v});lLast=n;lshown='';l88(s);files();}
  catch(e){m.textContent=e.message||'pas de réponse';m.className='err';}
}
$('lreload').onclick=async()=>{
  try{await lpost({reload:true});lshown='';lmsg('lmsg','relecture demandée',true);}catch(e){lmsg('lmsg',e.message,false);}
};
$('lid').addEventListener('input',()=>lidEdited=true);
$('lidsave').onclick=async()=>{
  try{const s=await lpost({identifier:+$('lid').value});lidEdited=false;l88(s);files();
    lmsg('lidmsg',s.saved?'Enregistré et envoyé au L88':'Envoyé, mais non enregistré (LittleFS)',s.saved);}
  catch(e){lmsg('lidmsg',e.message,false);}
};

async function files(){
  try{
    const r=await fetch('/api/files');const f=await r.json();
    $('fsinfo').textContent=f.available?('Mémoire LittleFS : '+f.used+' octets utilisés sur '+f.total+'.'):'LittleFS indisponible : les réglages ne sont pas enregistrés.';
    $('files').innerHTML=Object.entries(f.files).map(([n,s])=>
      '<tr><td>/config/'+n+'.json</td><td>'+s+' o</td><td><a href="/api/config?name='+encodeURIComponent(n)+'">télécharger</a></td></tr>').join('')
      ||'<tr><td colspan="3">aucun fichier pour l\'instant</td></tr>';
  }catch(e){}
}
async function central(){
  try{
    const c=await (await fetch('/api/centrale')).json();
    $('uid').textContent=c.uid;$('usrc').textContent=c.source;
    $('hash').textContent=c.hash;$('hchg').textContent=c.hashChanges?(c.hashChanges+' changement(s) après collision'):'aucune collision';
    $('muid').textContent=c.macUid;
  }catch(e){}
}
function umsg(t,ok){const m=$('umsg');m.textContent=t;m.className='msg '+(ok?'ok':'err');}
async function setUid(v){
  if(!confirm('Enregistrer l\'UID '+v+' et redémarrer la centrale ?\nTous les décodeurs mfx vont se réinscrire.'))return;
  try{
    const r=await fetch('/api/centrale',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({uid:v})});
    const s=await r.json();
    if(!r.ok)umsg(s.error||'erreur',false);
    else{umsg('UID '+s.uid+' enregistrée, la centrale redémarre…',true);setTimeout(central,8000);}
  }catch(e){umsg('pas de réponse de la centrale',false);}
}
$('setuid').onclick=()=>setUid($('nuid').value.trim().toUpperCase());
$('macuid').onclick=()=>setUid('MAC');
function nmsg(t,ok){const m=$('nmsg');m.textContent=t;m.className='msg '+(ok?'ok':'err');}
function dhcpUi(){const d=$('dhcp').checked;['ip','gw','mask'].forEach(i=>$(i).disabled=d);}
let netLoaded=false;
async function net(){
  try{
    const n=await (await fetch('/api/network')).json();
    $('nstate').textContent=n.connected?n.ssidNow:'non connectée';
    $('nsig').textContent=n.connected?(n.ipNow+' · '+n.rssi+' dBm'):'';
    $('nap').textContent=n.ap.on?'ouvert':'fermé';
    $('napi').textContent=n.ap.on?(n.ap.name+' · '+n.ap.ip+' · '+n.ap.clients+' client(s)'):n.ap.name;
    $('nhost').textContent=n.settings.hostname+'.local';$('nmac').textContent='MAC '+n.mac;
    if(!netLoaded){ // the fields once: not while the user types
      const s=n.settings;netLoaded=true;
      $('ssid').value=s.ssid;$('dhcp').checked=s.dhcp;$('ip').value=s.ip;$('gw').value=s.gateway;$('mask').value=s.subnet;
      $('host').value=s.hostname;
      $('pwhint').textContent=s.passwordSet?'vide : inchangé':'8 à 63 caractères';
      $('aphint').textContent=s.apPasswordDefault?'vide : inchangé (« mfxtrack » par défaut)':'vide : inchangé';
      dhcpUi();
    }
  }catch(e){}
}
$('dhcp').onchange=dhcpUi;
$('nscan').onclick=async()=>{
  nmsg('recherche…',true);$('nscan').disabled=true;
  try{
    const l=await (await fetch('/api/scan')).json();
    l.sort((a,b)=>b.rssi-a.rssi);
    $('ssids').innerHTML=l.map(x=>'<option value="'+x.ssid.replace(/"/g,'&quot;')+'">'+x.rssi+' dBm'+(x.open?' (ouvert)':'')+'</option>').join('');
    nmsg(l.length+' réseau(x) : cliquez dans le champ Réseau pour choisir',true);
  }catch(e){nmsg('recherche impossible',false);}
  $('nscan').disabled=false;
};
$('nsave').onclick=async()=>{
  const b={ssid:$('ssid').value.trim(),password:$('pw').value,dhcp:$('dhcp').checked,ip:$('ip').value.trim(),
    gateway:$('gw').value.trim(),subnet:$('mask').value.trim(),hostname:$('host').value.trim(),apPassword:$('appw').value};
  const where=b.dhcp?('http://'+(b.hostname||'mfx-track-station')+'.local/'):('http://'+b.ip+'/');
  if(!confirm('Enregistrer ces réglages et redémarrer la centrale ?\nEnsuite, la page sera sur '+where+' (réseau « '+b.ssid+' »).'))return;
  try{
    const r=await fetch('/api/network',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)});
    const s=await r.json();
    if(!r.ok)nmsg(s.error||'erreur',false);
    else nmsg('Enregistré, la centrale redémarre. Rejoignez le réseau « '+b.ssid+' », puis '+where,true);
  }catch(e){nmsg('pas de réponse de la centrale',false);}
};
lrefresh();files();central();net();setInterval(lrefresh,1000);setInterval(net,5000);
