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
#notice:not(:empty){position:sticky;bottom:10px;padding:12px 16px;background:#d6edff;color:#0a1723;border-radius:10px;display:block;margin-top:16px}
</style>
<header><svg viewBox="0 0 36 36" width="36" height="36" aria-hidden="true"><path stroke="#83dcff" stroke-width="2" d="M6 13v21M18 5v21M30 2v17"/><path stroke="#83dcff" stroke-width="6" d="M6 17v12M18 10v9M30 6v8"/></svg><h1>SmallTV Markets</h1></header>
<form id="prefs" action="/save" method="post">
<section><h2>Wi-Fi</h2><p id="network">Connect to your 2.4 GHz network.</p>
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
<details><summary>Firmware update</summary>
<form id="ota" action="/update" method="post" enctype="multipart/form-data">
<p>Use a trusted SmallTV PRO app image. Keep power connected until the display restarts.</p>
<label>App image<input name="firmware" type="file" accept=".bin" required></label>
<button class="secondary">Install firmware</button>
</form></details>
<output id="notice" role="status"></output>
<script>
const prefs = document.querySelector('#prefs')
const fields = prefs.elements
const source = document.querySelector('#source')
const notice = document.querySelector('#notice')
function updateFields() {
  const local = source.selectedIndex === 1
  document.querySelector('#bridge').hidden = !local
  fields.bridge.disabled = !local
  fields.bridge.required = local
  document.querySelector('#level').value = fields.brightness.value + '%'
}
source.onchange = fields.brightness.oninput = updateFields
async function loadSettings() {
  const response = await fetch('/settings')
  const config = await response.json()
  if (config.saved) {
    document.querySelector('#network').textContent = 'Leave both fields blank to keep the saved network.'
  }
  fields.ssid.required = !config.saved
  for (const key of ['symbols','interval','alert','brightness','rotate','bridge']) {
    fields[key].value = config[key]
  }
  source.selectedIndex = config.bridge ? 1 : 0
  updateFields()
  prefs.querySelector('button').disabled = false
}
loadSettings().catch(() => {
  notice.value = 'Join the screen’s setup network and reload this page.'
})
for (const form of document.forms) {
  form.onsubmit = async (event) => {
    event.preventDefault()
    const ota = form.id === 'ota'
    if (ota && !confirm('Replace the installed firmware and restart?')) {
      return
    }
    const data = new FormData(form)
    const buttons = document.querySelectorAll('button')
    for (const button of buttons) {
      button.disabled = true
    }
    notice.value = ota ? 'Installing… Keep power connected.' : 'Saving…'
    try {
      const response = await fetch(form.action, {
        method: 'POST', headers: {'X-Setup': '1'},
        body: ota ? data : new URLSearchParams(data)
      })
      notice.value = await response.text()
      if (response.ok) {
        return
      }
    } catch {
      notice.value = 'Connection lost. Check the display before retrying.'
    }
    for (const button of buttons) {
      button.disabled = false
    }
  }
}
</script></html>)HTML";
