import { createServer } from 'node:http'
import { isIPv4 } from 'node:net'

const [host, device] = process.argv.slice(2)
const key = process.env.TW_API_KEY
const hours = new Map([['15m', 9], ['1h', 33], ['4h', 132]])
function privateIP(address) {
  return isIPv4(address) && /^(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.)/.test(address)
}

if (!key || !privateIP(host) || !privateIP(device)) {
  console.error('Set TW_API_KEY and run node bridge.mjs <LAN IPv4> <display IPv4>')
  process.exit(1)
}

let last = 0
createServer(async (req, res) => {
  function finish(code, body = []) {
    const text = JSON.stringify(body)
    res.writeHead(code, {
      'Content-Type': 'application/json',
      'Content-Length': Buffer.byteLength(text),
      'Cache-Control': 'no-store'
    })
    res.end(text)
  }

  if (req.socket.remoteAddress !== device || req.method !== 'GET') {
    return finish(403)
  }
  try {
    const url = new URL(req.url, 'http://localhost')
    const symbol = url.searchParams.get('symbol') || ''
    const interval = url.searchParams.get('interval')
    if (url.pathname !== '/bars' || !/^[A-Z0-9]{1,10}$/.test(symbol) || !hours.has(interval)) {
      return finish(400)
    }
    if (Date.now() - last < 20000) {
      return finish(429)
    }
    last = Date.now()
    const path = '/v1/instruments/' + symbol + '/ohlc?interval=' + interval + '&hours=' + hours.get(interval)
    const response = await fetch('https://api.tickers.watch' + path, {
      headers: { Authorization: 'Bearer ' + key },
      redirect: 'error',
      signal: AbortSignal.timeout(4500)
    })
    if (!response.ok) {
      return finish(response.status)
    }
    const { data } = await response.json()
    if (data.ticker !== symbol || data.interval !== interval || !Array.isArray(data.bars)) {
      return finish(502)
    }
    const bars = data.bars.slice(-32).map(b => {
      return [b.time * 1000, b.open, b.high, b.low, b.close, b.volume]
    })
    finish(200, bars)
  } catch {
    finish(502)
  }
}).listen(8787, host)
