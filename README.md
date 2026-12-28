# SmallTV Markets

A market display for the **GeekMagic SmallTV PRO** with the original ESP32, 8 MB flash, 240 × 240 ST7789 panel and top touch pad.

<img alt="BTC perpetual price, candles and volume" src="preview/btc.png" width="240"> <img alt="TSLA perpetual price, candles and volume" src="preview/tsla.png" width="240">

These are snapshots from the firmware renderer using recorded market data. **Experimental.** On one SmallTV PRO originally running V3.4.88EN, we tested Wi-Fi setup, long-press setup entry, stock app backup and OTA updates. Stock restore remains untested on hardware.

## What the screen shows

- The default watchlist is BTC, ETH, TSLA and XAU. Prices come from [Binance USDⓈ-M futures](https://developers.binance.com/docs/derivatives/usds-margined-futures/market-data/rest-api/Kline-Candlestick-Data) over HTTPS. These are USDT perpetual contracts, including the stock and gold tickers. No account or key is needed for this feed.
- The large price is the latest candle close. The percentage runs from the first visible open to the latest close. The chart holds up to 32 candles of 15 minutes, 1 hour or 4 hours. The dashed line marks the latest close. The bars below show quote volume.
- The display polls one symbol every five seconds in rotation. Four symbols each refresh about every 20 seconds. A single timeout or TLS memory allocation failure gets one retry on the next poll. Feed errors appear in the footer. STALE means the displayed quote is old.
- A move of 2% in either direction from the current candle open brings that symbol forward once per candle. Adjust the threshold or set it to zero to disable alerts. Alerts are local and sampled at refresh time.

## Build

Use Python 3.12 in a virtual environment. Run from the project root.

```sh
python -m pip install platformio==6.1.18 intelhex==2.3.0
pio run
```

The app image is `.pio/build/smalltv-pro/firmware.bin`. The build targets two 0x220000-byte OTA slots at 0x10000 and 0x230000. Board wiring is SPI mode 3, clock 18, MOSI 23, DC 2, reset 4, CS grounded, active-low backlight 25 and touch 32.

## Before installing

**Each update overwrites the inactive app slot.** Check your board revision, wiring and partition layout first. Other SmallTV models, including Ultra, are incompatible. Make a full 8 MB serial backup and keep it private. It may contain Wi-Fi credentials. A failed first boot can require opening the case and using a 3.3 V USB-UART adapter. The USB-C port supplies power only. Keep power stable during writes.

See the [PRO hardware and recovery notes](https://giovi321.github.io/smalltv-mod/getting-started/flashing/#smalltv-pro-classic-esp32-8-mb), a [community report on custom OTA](https://github.com/GeekMagicClock/smalltv-pro/issues/207) and the [vendor firmware repository](https://github.com/GeekMagicClock/smalltv-pro). This is an independent project.

When ready, use **System → Firmware Update** in the stock web interface and select the app-only `firmware.bin`. Never upload a bootloader, partition table or merged factory image. The new app uses its own NVS namespace and leaves the stock filesystem unmounted. There is no guaranteed automatic rollback.

## Set up and use

1. Join the **Markets-XXXX** Wi-Fi network with the random 8-digit password on the display. Include any leading zeros. Each setup session generates a new password. Stay connected even if your phone warns that the network has no internet.
2. Open <http://192.168.4.1/>. Enter your 2.4 GHz network and up to eight comma-separated symbols without the USDT suffix. Save to restart. The device needs DNS and NTP as well as access to the selected feed.
3. Tap the top to advance. Hold for three seconds to restart in setup mode. You can change brightness, cycle time, alerts and the data source here. Leave both network fields blank to keep an existing connection.
4. Use the hotspot or pair a browser on the same LAN to change settings and upload firmware. Before another update, check **Stock firmware** below. The updater checks image integrity but does not authenticate the publisher.

If initial Wi-Fi association fails for 90 seconds, the device reopens setup. With a saved network it retries normal operation after five minutes. Keep fingers off the touch pad while it calibrates at startup.

## Manage over the local network

Install a LAN-capable build once through the hotspot. On the same Wi-Fi subnet, visit `https://markets-xxxx.local/` using the four characters from the hotspot name. If mDNS is unavailable, use `https://` and the display’s local IPv4 address. Keep the service on a trusted LAN and do not forward port 443.

1. The display generates its own self-signed certificate. The browser may show a warning. Inspect the certificate and select **Show code on display** on the pairing page. Before entering the code, compare the certificate’s SHA-256 fingerprint with both lines on the display. Stop if they differ.
2. Enter the six-digit code within 90 seconds on the requesting device. Three incorrect attempts invalidate the code. Wait two minutes from the first request to request another.
3. Use **Save and restart** or **Firmware update**. After restart, reload the same address. The browser keeps a secure cookie for up to one year. Only one browser is paired at a time. Choose **Unpair this browser** to revoke it. Pairing another browser replaces the previous one.
4. Keep the hotspot as a fallback if Wi-Fi changes or the local address stops working. Stock backup and restore remain hotspot-only. A full flash dump now also contains the device’s private key.

The paired **Wi-Fi** panel shows signal strength in dBm, the channel and the connected access point's radio address (BSSID). Select **Refresh** to check the current connection without losing edits. On a mesh network, use **Name node** to label a BSSID in this browser. Names are local to the page address and stay in the browser until cleared. To remove a name, choose **Rename** and leave it blank.

**Connection diagnostics** shows a snapshot of successful quotes, failed attempts (including retries), Wi-Fi disconnects and failed memory allocations. The latest error stays visible after recovery. Times are relative to the last refresh. The display keeps these counters in RAM until it restarts.

## Back up or restore the stock app

Install this build directly from the vendor updater to keep the current stock app in the other OTA slot. The feature is accessible only after Markets boots. It cannot rescue a failed first boot.

In **Stock firmware**, Markets checks the other slot against [GeekMagic PRO releases](https://github.com/GeekMagicClock/smalltv-pro/tree/main/firmware) V3.4.88EN, V3.4.82EN and V3.4.80EN. Both actions require a matching ESP32 image digest and the expected two-slot layout. Unknown or damaged images leave both actions unavailable.

- **Download backup** saves the verified app as a `.bin` file. It excludes unused space, the bootloader, partition table, settings and media. Keep a separate full serial backup for complete recovery.
- **Restore stock firmware** asks for confirmation, checks the app again, selects that slot and restarts. The setup hotspot disconnects. This leaves the Markets app in its slot and does not reset device data.

**A second OTA upload from Markets can erase the stock app even if the upload fails.** To keep one-click recovery, restore stock first and install the next Markets build from the vendor updater. If you choose to overwrite the other slot in **Firmware update**, save the backup first. You can upload that trusted backup later through **Firmware update** while Markets still boots.

## Optional tickers.watch bridge

For the [tickers.watch API](https://tickers.watch/docs/api), use Node.js 22 or newer on a trusted LAN computer. Reserve stable private IPv4 addresses for the computer and display. Supply `TW_API_KEY` in the server environment and keep it out of the firmware and Git.

```sh
node bridge.mjs <computer-ip> <display-ip>
```

Choose **tickers.watch via LAN bridge** and enter the computer's address. The bridge binds TCP port 8787 only on that address and accepts requests only from the specified display IP. Market data travels over plain HTTP on the LAN. Keep the port private. The bridge requests candles from the documented HTTPS API and sends only the latest 32 bars. Use tickers.watch symbols for this mode. One symbol is polled every 30 seconds across the watchlist, so four symbols each refresh about every two minutes. API quotas apply.
