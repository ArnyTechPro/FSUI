#include <WiFi.h>
#include "fsui.h"

const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASS = "YOUR_PASS";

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
  opt.auth_realm= "LittleFS Web Explorer";

  fsui::Ui::begin(server, opt);

  // Optional 404 fallback to serve sandboxed files
  server.onNotFound([](){
    if(fsui::Ui::tryServeOnNotFound(server, server.uri())) return;
    server.send(404,"text/plain","Not Found");
  });

  server.begin();
}

void loop(){ server.handleClient(); }
