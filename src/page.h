#pragma once

static const char settingsPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SmallTV Markets</title>
<style>
*{box-sizing:border-box}
body{margin:0 auto;max-width:560px;padding:32px 20px 60px;background:#0a1018;color:#f4f8fc;font:16px/1.45 system-ui,sans-serif;color-scheme:dark}
header,section{border-bottom:1px solid #2c3541;padding:0 0 20px;margin-bottom:22px}
header{display:flex;align-items:center;gap:12px}
h1,h2,p{margin:0}h1{font-size:24px;letter-spacing:-.8px}h2{font-size:18px}
p,small{color:#abb9c8;font-size:14px;display:block;margin-top:6px}
[hidden]{display:none}label{display:block;font-size:14px;font-weight:550;margin-top:16px}
input,select,button{font:inherit;font-size:16px;border:1px solid #344252;border-radius:9px;background:#141f2b;width:100%;padding:12px;margin-top:6px;color:inherit}
input:focus,select:focus{outline:2px solid #96dcff}input[type=range]{padding:0;accent-color:#96dcff}
.row{display:grid;grid-template-columns:1fr 1fr;gap:14px}
button{font-weight:650;background:#9adfff;color:#0a1723;border:0;margin:20px 0 0;cursor:pointer}
button:disabled{opacity:.5}button.secondary{background:#203146;color:#c4e9ff}
details{margin-top:26px}summary{cursor:pointer;color:#bed2e5}output{color:#96dcff}
#stock{margin-top:26px;border-top:1px solid #2c3541;padding-top:20px}
#stock button{margin-top:12px}#restore{background:transparent;border:1px solid #50647b;color:#d9e6f4}
#replace{display:flex;gap:10px;align-items:flex-start;color:#ffc582}
input[type=checkbox]{margin:3px 0 0;width:18px;height:18px;flex:none}
#notice:not(:empty){position:sticky;bottom:10px;padding:12px 16px;background:#d6edff;color:#0a1723;border-radius:10px;display:block;margin-top:16px}
#code{letter-spacing:.35em;text-align:center;font-size:24px;font-variant-numeric:tabular-nums}
#pair{border:0}#pair p{margin:12px 0}
#wifi:not([hidden]){display:grid;grid-template-columns:minmax(0,1fr) auto;align-items:center;gap:10px 6px;margin:12px 0 16px;padding:14px;background:#111e2b;border-radius:10px;font-size:14px;color:#abb9c8}
#wifi button{width:auto;margin:0;padding:7px 9px;font-size:14px}
#signal{display:flex;align-items:center;flex-wrap:wrap;gap:7px}
#signal strong{color:#f4f8fc;font-size:17px;white-space:nowrap}
#bars{display:flex;align-items:end;gap:2px}
#bars i{width:4px;border-radius:1px;background:#344252}
#bars .on{background:#84dcff}
#node{overflow-wrap:anywhere}
#bssid{display:block;color:#f4f8fc;margin-top:3px}
#diagnostics{margin:0 0 16px;font-size:14px}
#diagnostics p{white-space:pre-line;line-height:1.65;font-variant-numeric:tabular-nums}
#logout{margin-top:28px;color:#abb9c8;font-size:14px}
</style>
<header><svg viewBox="0 0 36 36" width="36" height="36" aria-hidden="true"><path stroke="#83dcff" stroke-width="2" d="M6 13v21M18 5v21M30 2v17"/><path stroke="#83dcff" stroke-width="6" d="M6 17v12M18 10v9M30 6v8"/></svg><h1>SmallTV Markets</h1></header>
<section id="pair" hidden>
<h2>Pair this browser</h2>
<p>Request a code from your SmallTV. Pairing here signs out the previous browser.</p>
<button id="pairStart" type="button">Show code on display</button>
<form id="verify" hidden>
<label>Code on your display<input id="code" inputmode="numeric" autocomplete="one-time-code" pattern="[0-9]{6}" maxlength="6" required></label>
<p>Valid for 90 seconds. Before entering the code, match the SHA-256 fingerprint on the display to the certificate in your browser.</p>
<button id="pairSubmit">Pair browser</button>
</form></section>
<main id="manage" hidden>
<h2>Wi-Fi</h2>
<div id="wifi" hidden>
<div id="signal" role="status"><span id="bars" aria-hidden="true"></span><strong id="rssi"></strong><span id="channel"></span></div>
<button type="button" class="secondary" id="refreshWifi">Refresh</button>
<div id="node"><span id="nodeTitle"></span><code id="bssid"></code></div>
<button type="button" class="secondary" id="nameNode">Name node</button>
</div>
<details id="diagnostics" hidden><summary>Connection diagnostics</summary><p></p></details>
<form id="prefs" action="/save" method="post">
<section><p id="network">Connect to your 2.4 GHz network.</p>
<label>Network name<input name="ssid" maxlength="32" autocapitalize="off" autocomplete="off" spellcheck="false"></label>
<label>Password<input name="password" type="password" maxlength="64" autocomplete="new-password"></label></section>
<section><h2>Watchlist</h2>
<label>Symbols<input name="symbols" required maxlength="94" autocapitalize="characters" spellcheck="false"></label>
<small>Up to 8 comma-separated tickers. Use BTC, ETH, TSLA or XAU without the USDT suffix.</small>
<div class="row"><label>Candle interval<select name="interval"><option value="0">15 minutes</option><option value="1">1 hour</option><option value="2">4 hours</option></select></label>
<label>Move alert (%)<input name="alert" required type="number" min="0" max="100" step="0.1"></label></div>
<small>Shows an alert when the price moves this far from the current candle open. Use 0 to turn alerts off.</small>
<label>Data source<select id="source"><option>Binance USDT perpetuals</option><option>tickers.watch via LAN bridge</option></select></label>
<label id="bridge" hidden>Bridge IPv4 address<input name="bridge" inputmode="decimal" maxlength="15" placeholder="Private LAN address"></label>
</section><h2>Display</h2>
<label>Brightness &nbsp; <output id="level"></output><input type="range" name="brightness" min="5" max="100"></label>
<label>Rotate symbols<select name="rotate"><option value="0">Tap to switch</option><option value="10">Every 10 seconds</option><option value="30">Every 30 seconds</option><option value="60">Every minute</option></select></label>
<button disabled>Save and restart</button>
</form>
<section id="stock">
<h2>Stock firmware</h2>
<p id="stockState">Checking the other app slot…</p>
<div id="recovery" hidden>
<small>Backup includes only the original app. Settings, media and the bootloader are excluded.</small>
<button type="button" id="backup" class="secondary">Download backup</button>
<button type="button" id="restore">Restore stock firmware</button>
</div>
</section>
<details><summary>Firmware update</summary>
<form id="ota" action="/update" method="post" enctype="multipart/form-data">
<p>Use a trusted SmallTV PRO app image. Keep power connected until the display restarts.</p>
<label>App image<input name="firmware" type="file" accept=".bin" required></label>
<label id="replace"><input type="checkbox" required>I understand that uploading erases the other app slot and any stock recovery copy in it.</label>
<button class="secondary" disabled>Install firmware</button>
</form></details>
<button class="secondary" type="button" id="logout" hidden>Unpair this browser</button>
</main>
<output id="notice" role="status"></output>
<script>
const prefs = document.querySelector('#prefs')
const fields = prefs.elements
const source = document.querySelector('#source')
const notice = document.querySelector('#notice')
const lan = location.protocol === 'https:'
const manage = document.querySelector('#manage')
const pair = document.querySelector('#pair')
const pairStart = document.querySelector('#pairStart')
const verify = document.querySelector('#verify')
const code = document.querySelector('#code')
const logout = document.querySelector('#logout')
const refreshWifi = document.querySelector('#refreshWifi')
const nameNode = document.querySelector('#nameNode')
const bssid = document.querySelector('#bssid')
const buttons = manage.querySelectorAll('button')
const headers = {'X-Setup': '1'}
let timer
function showNode(name) {
  document.querySelector('#nodeTitle').textContent = name ? 'Mesh node · ' + name : 'Mesh node (BSSID)'
  nameNode.textContent = name ? 'Rename' : 'Name node'
}
nameNode.onclick = () => {
  const key = 'node:' + bssid.textContent
  try {
    const name = prompt('Name this node in this browser. Leave blank to remove its name.', localStorage.getItem(key) || '')
    if (name === null) return
    if (name.trim()) localStorage.setItem(key, name.trim())
    else localStorage.removeItem(key)
    showNode(name.trim())
  } catch {
    notice.value = 'Could not save the node name in this browser.'
  }
}
function showWifi(wifi, diag) {
  document.querySelector('#wifi').hidden = false
  document.querySelector('#rssi').textContent = wifi ? wifi.rssi + ' dBm' : 'Signal unavailable'
  document.querySelector('#channel').textContent = wifi ? 'Channel ' + wifi.channel : ''
  document.querySelector('#node').hidden = nameNode.hidden = !wifi
  bssid.textContent = wifi ? wifi.bssid : ''
  const bars = document.querySelector('#bars')
  bars.replaceChildren()
  const details = document.querySelector('#diagnostics')
  details.hidden = !diag
  if (diag) {
    const signal = rssi => rssi ? ' · ' + rssi + ' dBm' : ''
    const tls = diag.tls ? ' · TLS ' + diag.tls : ''
    details.querySelector('p').textContent = [
      'Snapshot at ' + diag.uptime + 's since boot',
      'Quotes received ' + diag.ok + (diag.ok ? ' · last ' + diag.okAge + 's ago' : ''),
      'Feed errors ' + diag.errors,
      diag.errors && diag.error + tls + signal(diag.errorRssi) + ' · ' + diag.errorAge + 's ago',
      'Wi-Fi disconnects ' + diag.disconnects,
      diag.disconnects && 'Reason ' + diag.reason + signal(diag.rssi) + ' · ' + diag.disconnectAge + 's ago',
      'Failed allocations ' + diag.failed,
      diag.failed && diag.bytes + ' B requested · ' + diag.allocAge + 's ago',
      'Minimum free heap ' + diag.min + ' B',
      'Largest free block ' + diag.largest + ' B'
    ].filter(Boolean).join('\n')
  }
  if (!wifi) return
  for (const threshold of [-128, -80, -70, -60]) {
    const bar = document.createElement('i')
    bar.style.height = (bars.childElementCount + 1) * 4 + 'px'
    if (wifi.rssi >= threshold) bar.className = 'on'
    bars.append(bar)
  }
  try {
    showNode(localStorage.getItem('node:' + wifi.bssid))
  } catch {
    showNode('')
    nameNode.hidden = true
  }
}
refreshWifi.onclick = async () => {
  refreshWifi.disabled = true
  try {
    await loadSettings(true)
  } catch {
    showWifi()
  } finally {
    refreshWifi.disabled = logout.disabled
  }
}
function lock() {
  clearTimeout(timer)
  manage.hidden = true
  prefs.reset()
  document.querySelector('#ota').reset()
  pair.hidden = false
  verify.hidden = true
  code.value = ''
  pairStart.hidden = false
  notice.value = ''
}
async function pairRequest(body) {
  pairStart.disabled = verify.querySelector('button').disabled = true
  notice.value = ''
  try {
    const response = await fetch('/pair', {method:'POST', headers, body})
    if (response.status === 202) {
      pairStart.hidden = true
      verify.hidden = false
      code.focus()
      timer = setTimeout(lock, 90000)
    } else if (response.ok) {
      clearTimeout(timer)
      verify.hidden = true
      notice.value = 'Paired. Loading settings…'
      await loadSettings().catch(() => {
        notice.value = 'Paired. Reload this page to view your settings.'
      })
    } else {
      notice.value = await response.text()
    }
  } catch {
    notice.value = 'Could not reach your display. Please retry.'
  } finally {
    code.value = ''
    pairStart.disabled = verify.querySelector('button').disabled = false
  }
}
pairStart.onclick = () => pairRequest()
verify.onsubmit = event => {
  event.preventDefault()
  pairRequest(code.value)
}
logout.onclick = async () => {
  try {
    const response = await fetch('/logout', {method:'POST', headers})
    if (response.ok || response.status === 401) return lock()
    notice.value = await response.text()
  } catch {
    notice.value = 'Could not unpair. Check the connection.'
  }
}
let stock
let stockBytes
function updateFields() {
  const local = source.selectedIndex === 1
  document.querySelector('#bridge').hidden = !local
  fields.bridge.disabled = !local
  fields.bridge.required = local
  document.querySelector('#level').value = fields.brightness.value + '%'
}
source.onchange = fields.brightness.oninput = updateFields
async function readSettings() {
  const response = await fetch('/settings', {headers})
  if (lan && response.status === 401) {
    lock()
    return
  }
  if (!response.ok) {
    throw new Error('Settings unavailable')
  }
  const config = await response.json()
  stock = config.stock
  stockBytes = config.stockBytes
  document.querySelector('#stockState').textContent = stock
    ? 'GeekMagic ' + stock + ' verified in the other app slot.'
    : 'No verified GeekMagic app found. Backup and restore are unavailable.'
  document.querySelector('#recovery').hidden = !stock
  return config
}
async function loadSettings(wifiOnly = false) {
  let config
  try {
    config = await readSettings()
  } catch (error) {
    if (!lan) throw error
    await new Promise(resolve => setTimeout(resolve, 1000))
    config = await readSettings()
  }
  if (!config) return
  if (lan) showWifi(config.wifi, config.diag)
  if (wifiOnly) return
  notice.value = ''
  pair.hidden = true
  manage.hidden = false
  logout.hidden = !lan
  document.querySelector('#stock').hidden = lan
  if (config.saved) {
    document.querySelector('#network').textContent = 'Leave both fields blank to keep the saved network.'
  }
  fields.ssid.required = !config.saved
  for (const key of ['symbols','interval','alert','brightness','rotate','bridge']) {
    fields[key].value = config[key]
  }
  source.selectedIndex = config.bridge ? 1 : 0
  updateFields()
  for (const button of buttons) {
    button.disabled = false
  }
}
loadSettings().catch(() => {
  notice.value = lan ? 'Check the display connection and reload.' : 'Join the screen’s setup network and reload this page.'
})
async function request(url, message, body, extra = {}) {
  for (const button of buttons) {
    button.disabled = true
  }
  if (url === '/update') {
    document.querySelector('#replace input').checked = false
    document.querySelector('#recovery').hidden = true
    document.querySelector('#stockState').textContent = 'Replacing the other app slot…'
  }
  notice.value = message
  try {
    const response = await fetch(url, {
      method: body ? 'POST' : 'GET', headers: {...headers, ...extra}, body
    })
    if (lan && response.status === 401) return lock()
    if (response.ok && !body) {
      const file = await response.blob()
      if (file.size !== stockBytes || file.type !== 'application/octet-stream') {
        throw new Error('Incomplete backup')
      }
      const link = document.createElement('a')
      link.href = URL.createObjectURL(file)
      link.download = 'FW_SmallTV-PRO_' + stock + '.bin'
      link.click()
      setTimeout(() => { URL.revokeObjectURL(link.href) }, 60000)
      notice.value = 'Download ready. Keep the .bin file somewhere safe.'
    } else {
      notice.value = await response.text()
      if (response.ok) {
        if (lan) notice.value += ' Reload this page after the display restarts.'
        return
      }
    }
  } catch {
    notice.value = body ? 'Connection lost. Check the display before retrying.' : 'Backup incomplete. Please retry.'
  }
  if (url === '/update' || url === '/restore') {
    try {
      await readSettings()
    } catch {
      document.querySelector('#recovery').hidden = true
      document.querySelector('#stockState').textContent = 'Could not verify the other slot. Reload setup.'
      prefs.querySelector('button').disabled = false
      return
    }
  }
  for (const button of buttons) {
    button.disabled = false
  }
}
document.querySelector('#backup').onclick = () => {
  request('/stock.bin?version=' + encodeURIComponent(stock), 'Reading stock firmware…')
}
document.querySelector('#restore').onclick = () => {
  if (confirm('Restart into GeekMagic ' + stock + '? Markets will stop and the setup hotspot will disconnect.')) {
    request('/restore', 'Checking stock firmware…', new URLSearchParams({version: stock}))
  }
}
prefs.onsubmit = event => {
  event.preventDefault()
  const data = new FormData(prefs)
  if (lan) {
    request('/save', 'Saving…', JSON.stringify(Object.fromEntries(data)), {'Content-Type':'application/json'})
  } else {
    request('/save', 'Saving…', new URLSearchParams(data))
  }
}
document.querySelector('#ota').onsubmit = event => {
  event.preventDefault()
  if (confirm('Overwrite the other app slot and restart? This removes any one-click recovery copy.')) {
    const data = new FormData(event.target)
    const extra = {'X-Replace-Slot': stock || 'unverified'}
    if (lan) {
      const file = data.get('firmware')
      if (!file.name.endsWith('.bin') || file.name.endsWith('.factory.bin') || file.size > 0x220000) {
        notice.value = 'Choose a SmallTV PRO app-only .bin file.'
        return
      }
      extra['Content-Type'] = 'application/octet-stream'
    }
    request('/update', 'Installing… Keep power connected.', lan ? data.get('firmware') : data, extra)
  }
}
</script></html>)HTML";
