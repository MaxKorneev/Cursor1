# ESP32 Captive Portal (ESP-IDF)

Features:
- SoftAP with custom SSID
- Minimal DNS server that resolves all queries to AP IP (captive portal)
- HTTP server with registration page and captive portal detection endpoints

Build and flash (ESP-IDF v5+):

```bash
idf.py set-target esp32
idf.py build flash monitor
```

Edit SSID/password in `main/main.c` (`WIFI_SSID`, `WIFI_PASS`).