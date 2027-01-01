#pragma once

static const char kWifiProvisioningPage[] = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="light">
<title>Lightinator Setup</title>
<style>
:root{font-family:system-ui,sans-serif;color:#202b32;background:#eef2f3}
*{box-sizing:border-box}
body{margin:0;padding:24px 16px;min-height:100vh;display:grid;place-items:center}
main{width:min(100%,420px)}
h1{font-size:1.35rem;margin:0 0 6px;color:#173c48}
p{margin:0 0 20px;color:#52656d;font-size:.95rem}
form{background:#fff;border:1px solid #d6e0e3;border-radius:8px;padding:20px}
label{display:block;font-size:.85rem;font-weight:600;margin:0 0 6px}
input{width:100%;height:44px;border:1px solid #aebdc2;border-radius:5px;padding:0 11px;font:inherit;margin-bottom:16px}
input:focus{outline:2px solid #168c84;outline-offset:1px;border-color:#168c84}
button{width:100%;height:46px;border:0;border-radius:5px;background:#087f77;color:#fff;font:600 1rem system-ui;cursor:pointer}
button:disabled{opacity:.55;cursor:wait}
#status{min-height:24px;margin-top:14px;font-size:.9rem;color:#43565e}
#status.error{color:#a12828}
#status.success{color:#176b3e}
</style>
</head>
<body>
<main>
<h1>Lightinator setup</h1>
<p>Connect this panel to your home Wi-Fi network.</p>
<form id="setup">
<label for="ssid">Network name</label>
<input id="ssid" name="ssid" autocomplete="username" maxlength="32" required>
<label for="password">Password</label>
<input id="password" name="password" type="password" autocomplete="current-password" maxlength="64">
<button id="submit" type="submit">Connect</button>
<div id="status" role="status" aria-live="polite"></div>
</form>
</main>
<script>
const form=document.getElementById('setup');
const button=document.getElementById('submit');
const status=document.getElementById('status');
const setStatus=(text,kind='')=>{status.textContent=text;status.className=kind;};
let pollTimer;
form.addEventListener('submit',async event=>{
  event.preventDefault();
  const ssid=document.getElementById('ssid').value.trim();
  const password=document.getElementById('password').value;
  if(!ssid)return;
  button.disabled=true;
  setStatus('Connecting...');
  try{
    const response=await fetch('/connect',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid,password})});
    const result=await response.json();
    if(!response.ok||!result.ok)throw new Error(result.error||'Could not start connection');
    let tries=0;
    pollTimer=setInterval(async()=>{
      tries++;
      try{
        const info=await fetch('/info?V=2',{cache:'no-store'}).then(r=>r.json());
        if(info.connection&&info.connection.connected){
          clearInterval(pollTimer);
          const ip=info.connection.ip||'';
          setStatus('Connected. Address: '+ip,'success');
          button.disabled=false;
        }
      }catch(ignore){}
      if(tries>=30){clearInterval(pollTimer);button.disabled=false;setStatus('Connection timed out. Check the password and try again.','error');}
    },1000);
  }catch(error){button.disabled=false;setStatus(error.message,'error');}
});
</script>
</body>
</html>)HTML";