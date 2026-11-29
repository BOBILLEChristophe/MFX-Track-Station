/*

   WebPage.h

   Page of the settings (WebUi.h), kept in the program. One section per
   subject; each one reads and writes its part of the JSON API.
   Colours and layout as the page of the locomotives of DCC_RMT_cutout.

*/

#pragma once

#include <Arduino.h> // PROGMEM

static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MFX Track Station · Réglages</title>
<style>
:root{
  --bg:#eef3f7;--panel:#fff;--ink:#17212d;--muted:#617184;--line:#d5e0e8;
  --brand:#116f89;--brand-dark:#153f50;--good:#197742;--good-bg:#dff3e5;
  --bad:#a92d25;--bad-bg:#fff0ee;--shadow:0 12px 30px rgba(26,56,72,.08)
}
*{box-sizing:border-box}
body{margin:0;background:linear-gradient(180deg,#e8eff4,#f7f9fb 54%,#edf3f7);color:var(--ink);
  font-family:Inter,ui-sans-serif,system-ui,-apple-system,"Segoe UI",sans-serif}
button,input{font:inherit}
input[type=text]{width:100%;padding:10px 12px;border:1px solid var(--line);border-radius:10px;font-family:ui-monospace,monospace}
button.ghost{background:#fff;color:var(--brand);border:1px solid var(--brand)}
input[type=password],select{width:100%;padding:10px 12px;border:1px solid var(--line);border-radius:10px;font:inherit;background:#fff}
input:disabled{background:#f3f6f8;color:var(--muted)}
.check{display:flex;gap:8px;align-items:center;font-weight:650;margin-top:16px}
.shell{max-width:980px;margin:auto;padding:14px 16px 40px}
.header{background:linear-gradient(120deg,var(--brand-dark),#176c82);color:#fff;padding:24px 28px;
  border-radius:22px;box-shadow:var(--shadow)}
.header h1{font-size:clamp(1.6rem,4vw,2.4rem);margin:0 0 6px}
.header p{margin:0;color:#dcebf0}
.card{background:var(--panel);border:1px solid var(--line);border-radius:18px;padding:20px 22px;
  margin-top:18px;box-shadow:var(--shadow)}
.card h2{margin:0 0 4px;font-size:1.25rem}
.hint{color:var(--muted);margin:0 0 16px;font-size:.95rem}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:14px}
label{display:block;font-weight:650;margin-bottom:6px}
label small{display:block;font-weight:400;color:var(--muted)}
input[type=number]{width:100%;padding:10px 12px;border:1px solid var(--line);border-radius:10px}
.actions{display:flex;gap:12px;align-items:center;margin-top:16px;flex-wrap:wrap}
button{background:var(--brand);color:#fff;border:0;border-radius:999px;padding:10px 22px;
  font-weight:700;cursor:pointer}
button:disabled{opacity:.5;cursor:default}
.msg{padding:8px 14px;border-radius:10px;display:none}
.msg.ok{display:block;background:var(--good-bg);color:var(--good)}
.msg.err{display:block;background:var(--bad-bg);color:var(--bad)}
.state{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:12px;margin-top:16px}
.tile{border:1px solid var(--line);border-radius:12px;padding:12px 14px}
.tile b{display:block;font-size:1.2rem;margin-top:4px}
.tile span{color:var(--muted);font-size:.9rem}
table{width:100%;border-collapse:collapse;margin-top:8px}
td,th{text-align:left;padding:8px 6px;border-bottom:1px solid var(--line)}
a{color:var(--brand)}
</style>
</head>
<body>
<div class="shell">
  <div class="header">
    <h1>MFX Track Station</h1>
    <p>Réglages de la centrale</p>
  </div>

  <div class="card" id="l88">
    <h2>Link S88 (L88 60883)</h2>
    <p class="hint">Nombre de modules S88 branchés sur chaque bus du L88 et temps de lecture.
      Un module branché mais non déclaré ne remonte rien.</p>
    <div class="grid">
      <div><label>Bus 1<small>RJ45 (S88-N), 0 à 31</small></label><input id="b1" type="number" min="0" max="31"></div>
      <div><label>Bus 2<small>RJ45 (S88-N), 0 à 31</small></label><input id="b2" type="number" min="0" max="31"></div>
      <div><label>Bus 3<small>6 broches (6088), 0 à 31</small></label><input id="b3" type="number" min="0" max="31"></div>
      <div><label>Temps de cycle<small>en ms, 10 à 1000</small></label><input id="cy" type="number" min="10" max="1000"></div>
    </div>
    <div class="actions">
      <button id="save">Enregistrer</button>
      <div class="msg" id="msg"></div>
    </div>
    <div class="state">
      <div class="tile"><span>L88 trouvé(s)</span><b id="found">–</b></div>
      <div class="tile"><span>Événements S88</span><b id="events">–</b></div>
      <div class="tile"><span>Dernier contact</span><b id="last">–</b></div>
    </div>
  </div>

  <div class="card" id="net">
    <h2>Réseau WiFi</h2>
    <p class="hint">Réseau de la maison, celui de Rocrail. Si la centrale ne le trouve pas en 15 s au démarrage, ou le perd 30 s,
      elle ouvre son propre point d'accès : connectez-vous-y, puis ouvrez <b>http://192.168.4.1/</b> pour régler le réseau ici.
      Elle réessaie le réseau de la maison toutes les 2 minutes. Après l'enregistrement, la centrale redémarre.</p>
    <div class="state">
      <div class="tile"><span>Connexion</span><b id="nstate">–</b><span id="nsig"></span></div>
      <div class="tile"><span>Point d'accès</span><b id="nap">–</b><span id="napi"></span></div>
      <div class="tile"><span>Nom sur le réseau</span><b id="nhost">–</b><span id="nmac"></span></div>
    </div>
    <div class="grid" style="margin-top:16px">
      <div><label>Réseau (SSID)</label><input id="ssid" type="text" maxlength="32" list="ssids"><datalist id="ssids"></datalist></div>
      <div><label>Mot de passe<small id="pwhint">8 à 63 caractères</small></label><input id="pw" type="password" maxlength="63" autocomplete="new-password"></div>
    </div>
    <label class="check"><input id="dhcp" type="checkbox"> Adresse automatique (DHCP)</label>
    <div class="grid" style="margin-top:12px">
      <div><label>Adresse IP<small>celle que Rocrail utilise</small></label><input id="ip" type="text"></div>
      <div><label>Passerelle</label><input id="gw" type="text"></div>
      <div><label>Masque</label><input id="mask" type="text"></div>
    </div>
    <div class="grid" style="margin-top:12px">
      <div><label>Nom sur le réseau<small>http://&lt;nom&gt;.local/</small></label><input id="host" type="text" maxlength="32"></div>
      <div><label>Mot de passe du point d'accès<small id="aphint">vide : inchangé</small></label><input id="appw" type="password" maxlength="63" autocomplete="new-password"></div>
    </div>
    <div class="actions">
      <button id="nsave">Enregistrer et redémarrer</button>
      <button id="nscan" class="ghost">Chercher les réseaux</button>
      <div class="msg" id="nmsg"></div>
    </div>
  </div>

  <div class="card" id="central">
    <h2>Identité sur le bus CAN</h2>
    <p class="hint">UID de la centrale, diffusée aux décodeurs mfx, et hash de ses trames CAN, calculé à partir de l'UID.
      Changer l'UID fait réinscrire tous les décodeurs, souvent avec de nouvelles adresses : à ne faire que sur une carte neuve
      ou pour reprendre l'UID d'une carte remplacée.</p>
    <div class="state">
      <div class="tile"><span>UID</span><b id="uid">–</b><span id="usrc"></span></div>
      <div class="tile"><span>Hash CAN</span><b id="hash">–</b><span id="hchg"></span></div>
      <div class="tile"><span>UID de l'adresse MAC</span><b id="muid">–</b></div>
    </div>
    <div class="grid" style="margin-top:16px">
      <div><label>Nouvelle UID<small>8 chiffres hexadécimaux, ex. 47A1B2C3</small></label><input id="nuid" type="text" maxlength="8"></div>
    </div>
    <div class="actions">
      <button id="setuid" class="ghost">Enregistrer cette UID</button>
      <button id="macuid" class="ghost">Prendre l'UID de l'adresse MAC</button>
      <div class="msg" id="umsg"></div>
    </div>
  </div>

  <div class="card">
    <h2>Fichiers de configuration</h2>
    <p class="hint" id="fsinfo">Mémoire LittleFS de l'ESP32.</p>
    <table><thead><tr><th>Fichier</th><th>Taille</th><th></th></tr></thead><tbody id="files"></tbody></table>
  </div>
</div>
<script>
const $=id=>document.getElementById(id);
let edited=false;
['b1','b2','b3','cy'].forEach(id=>$(id).addEventListener('input',()=>edited=true));
function show(s){
  if(!edited){$('b1').value=s.bus[0];$('b2').value=s.bus[1];$('b3').value=s.bus[2];$('cy').value=s.cycleMs;}
  $('found').textContent=s.found.length?s.found.join(', '):'aucun';
  $('events').textContent=s.events;
  $('last').textContent=s.events?('n° '+s.lastContact+(s.lastState?' occupé':' libre')):'–';
}
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='msg '+(ok?'ok':'err');}
async function refresh(){
  try{const r=await fetch('/api/l88');show(await r.json());}catch(e){}
}
async function files(){
  try{
    const r=await fetch('/api/files');const f=await r.json();
    $('fsinfo').textContent=f.available?('Mémoire LittleFS : '+f.used+' octets utilisés sur '+f.total+'.'):'LittleFS indisponible : les réglages ne sont pas enregistrés.';
    $('files').innerHTML=Object.entries(f.files).map(([n,s])=>
      '<tr><td>/config/'+n+'.json</td><td>'+s+' o</td><td><a href="/api/config?name='+encodeURIComponent(n)+'">télécharger</a></td></tr>').join('')
      ||'<tr><td colspan="3">aucun fichier pour l\'instant</td></tr>';
  }catch(e){}
}
$('save').onclick=async()=>{
  const body={bus:[+$('b1').value,+$('b2').value,+$('b3').value],cycleMs:+$('cy').value};
  $('save').disabled=true;
  try{
    const r=await fetch('/api/l88',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
    const s=await r.json();
    if(!r.ok){msg(s.error||'erreur',false);}
    else{edited=false;show(s);msg(s.saved?'Enregistré et envoyé au L88':'Appliqué, mais non enregistré (LittleFS)',s.saved);files();}
  }catch(e){msg('pas de réponse de la centrale',false);}
  $('save').disabled=false;
};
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
refresh();files();central();net();setInterval(refresh,2000);setInterval(net,5000);
</script>
</body>
</html>
)HTML";
