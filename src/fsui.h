// FSUI — Tiny LittleFS Web Explorer for ESP32
// Minimal web UI + REST API for LittleFS, served from PROGMEM.
// Drop-in: call fsui::Ui::begin(server, options) and open /fsui/.

#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <WebServer.h>

namespace fsui {

// Options for FSUI behavior.
struct Options {
  // Sandbox root the explorer is allowed to access.
  // Use "/" for full FS, or i.e. "/assets" to restrict.
  String root = "/";

  // Mount the FS inside begin(). Disable if you already called LittleFS.begin().
  bool   mount_on_begin = true;

  // Initialize SNTP for nicer upload timestamps.
  bool   ntp_timestamp  = true;

  // Basic Auth (set both to enable). Empty user disables auth.
  String auth_user = "";
  String auth_pass = "";
  String auth_realm = "LittleFS Explorer";
};

// Main API. All static for easy use.
class Ui {
public:
  static void begin(WebServer& server, const Options& opt = Options{});
  static bool isMounted();

  static void setRoot(const String& root);
  static const String& getRoot();

  // Optional helpers users may call in their own routes:
  static bool streamIfExists(WebServer& server, const String& abs_path);
  static bool tryServeOnNotFound(WebServer& server, const String& uri);

private:
  static void registerRoutes(WebServer& server);
};

} // namespace fsui
