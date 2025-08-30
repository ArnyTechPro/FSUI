# FSUI — Tiny LittleFS Web Explorer for ESP32

FSUI is a minimal file system explorer for ESP32 projects using LittleFS.  
It serves a clean web UI **directly from PROGMEM** (no files written to flash) and exposes a simple REST API.

![LittleFS Explorer Screenshot](docs/LittleFS_Explorer.png)

- UI: `GET /fsui/` (+ `/fsui/app.css`, `/fsui/app.js`)
- API: `GET /fsui/api/list`, `POST /fsui/api/upload`, `POST /fsui/api/mkdir`, `POST /fsui/api/rename`, `POST /fsui/api/delete`
- Sandbox the explorer to any folder (default `/`), e.g. `/assets`
- Optional HTTP **Basic Auth** across all `/fsui/*` endpoints
- No auto-redirect from `/` (you must open `/fsui/` explicitly)

## Install (Arduino IDE)

1. Download the ZIP and **Sketch → Include Library → Add .ZIP Library…**
2. Open: File → Examples → **FSUI → FsuiDemo**
3. Set Wi-Fi + `auth_user`/`auth_pass` if desired.
4. Visit `http://<esp32-ip>/fsui/`.

## Quick Start

```cpp
#include <WiFi.h>
#include "fsui.h"

const char* WIFI_SSID = "WIFI_SSID";
const char* WIFI_PASS = "WIFI_PASS";

WebServer server(80);

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while(WiFi.status()!=WL_CONNECTED){ delay(200); Serial.print("."); }
  Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());

  // Mount FS once (optional)
  LittleFS.begin();
  if(!LittleFS.exists("/assets")) LittleFS.mkdir("/assets");

  fsui::Options opt;
  opt.root = "/assets";           // sandbox to /assets (use "/" for full FS)
  opt.mount_on_begin = false;     // already mounted
  opt.ntp_timestamp = true;
  opt.auth_user = "admin";        // enable Basic Auth
  opt.auth_pass = "secret";
  opt.auth_realm= "LittleFS Explorer";

  fsui::Ui::begin(server, opt);

  // Optional 404 fallback to serve sandboxed files
  server.onNotFound([](){
    if(fsui::Ui::tryServeOnNotFound(server, server.uri())) return;
    server.send(404,"text/plain","Not Found");
  });

  server.begin();
}

void loop(){ server.handleClient(); }

```

## Options (defaults)

| Option            | Type    | Default               | Notes |
|-------------------|---------|-----------------------|-------|
| `root`            | String  | `"/"`                 | Sandbox root; all paths are restricted within this. |
| `mount_on_begin`  | bool    | `true`                | If true, FSUI calls `LittleFS.begin()` on start. |
| `format_on_fail`  | bool    | `true`                | If mount fails (e.g. **-84 corrupted dir pair**), auto-format and retry. |
| `ntp_timestamp`   | bool    | `true`                | Writes upload time (UTC) to `/.meta/<rel>.meta` if RTC set. |
| `auth_user`       | String  | `""`                  | Empty user **disables** auth (no Logout button). |
| `auth_pass`       | String  | `""`                  | — |
| `auth_realm`      | String  | `"FSUI"`              | Text shown in browser auth prompt. |

> Security note: HTTP Basic Auth sends credentials base64-encoded. Use HTTPS if possible (or keep on trusted LAN).

## UI Behavior

- **Enter-to-create**: press **Enter** in the “Folder name” field to create it.
- **Drag & drop** uploader with progress.
- **Breadcrumbs** and folder-first listing.
- **Logout button is hidden** automatically if `auth_user`/`auth_pass` are empty.

## Name & Path Validation

To keep things safe and portable:

- **Basenames** (file/folder name without slashes) must:
  - Length 1..64
  - Allowed chars: `A–Z a–z 0–9 _ . -` and **space**
  - Not `"."` or `".."`  
  - No leading/trailing **space** or **dot**
- **Operations** (mkdir, rename, delete, upload) are **restricted to `root`**; escaping is blocked.
- **Rename** changes **basename only** (no cross-directory moves via rename endpoint).
- Upload will auto-create parent folders under `root`.

## API

**List**  
`GET /fsui/api/list?path=/assets` → JSON:
```json
{
  "path": "/assets",
  "entries": [
    {"name":"img","path":"/assets/img","isDir":true,"count":3,"size":0,"meta":""},
    {"name":"logo.svg","path":"/assets/logo.svg","isDir":false,"count":-1,"size":1024,"meta":"2025-08-30 12:34:56 GMT"}
  ]
}
```

**Upload**  
`POST /fsui/api/upload` (multipart)  
Field name: `file`  
Use the upload **filename** to embed a subpath relative to current folder.

**Mkdir**  
`POST /fsui/api/mkdir` — form urlencoded: `dir=/assets/newFolder`

**Rename**  
`POST /fsui/api/rename` — `orig=/assets/a.txt&dest=b.txt`  
(renames `a.txt` → `b.txt` inside the same directory)

**Delete**  
`POST /fsui/api/delete` — `path=/assets/a.txt`

### HTTP Status (typical)
- `200` success  
- `400` bad/missing params  
- `403` outside root / not allowed  
- `409` rename target exists  
- `500` FS operation failed  
- `503` FS not mounted

## Meta Files

- Stored at `/.meta/<relative-path>.meta` (keeps content dirs clean).
- Created on upload; updated/moved on rename; removed on delete (folders clean their meta subtree).

## Troubleshooting

- **Mount failed (-84)**: enable `format_on_fail = true` (default) to auto-format and recover.
- **Auth prompt loops / UI unstyled**: clear stored credentials for the device host; CSS/JS were blocked by wrong auth cache.
- **“Erase all flash before sketch upload”**: **not required** for PROGMEM UI updates. Only needed when changing partition scheme, wiping NVS, or intentionally nuking the FS.

## Notes

- The root path **`/` is not auto-redirected** to `/fsui/`. Navigate directly to `/fsui/`.
- UI is served from **PROGMEM** for zero setup; LittleFS space remains for your data.
