#include "port.hpp"

#include <cstring>
#include <cstdio>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "sdkconfig.h"
#include "wifi_setup_page.hpp"
#if CONFIG_HG_BOARD_WS_ESP32S3_TOUCH_LCD_4B
#include "lan_settings_page.hpp"
#endif

namespace hgp {
namespace {

std::string random_hex(size_t bytes) {
  uint8_t random[16];
  esp_fill_random(random, bytes);
  constexpr char hex[] = "0123456789abcdef";
  std::string out;
  for (size_t i = 0; i < bytes; ++i) { out += hex[random[i] >> 4]; out += hex[random[i] & 15]; }
  return out;
}

std::string random_settings_code() {
  // Eight easy-to-read characters retain 40 random bits. O, I, 0 and 1 are
  // omitted so the on-screen code is easier to enter on a phone.
  constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
  static_assert(sizeof(alphabet) == 33);
  uint8_t random[8];
  esp_fill_random(random, sizeof(random));
  std::string code;
  code.reserve(sizeof(random));
  for (uint8_t byte : random) code += alphabet[byte & 31];
  return code;
}

esp_err_t error_response(httpd_req_t* req, const char* status, const std::string& message) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "application/json");
  auto result = hg::json::Value::object();
  result.set("error", message);
  return httpd_resp_sendstr(req, result.dump().c_str());
}

// The IPv4 address of a socket name. With IPv6 enabled, esp_http_server listens
// on a dual-stack IPv6 socket and lwIP reports IPv4 clients as ::ffff:a.b.c.d.
bool ipv4_of(const sockaddr_storage& addr, uint32_t& out) {
  if (addr.ss_family == AF_INET) {
    out = reinterpret_cast<const sockaddr_in&>(addr).sin_addr.s_addr;
    return true;
  }
#if CONFIG_LWIP_IPV6
  if (addr.ss_family == AF_INET6) {
    static constexpr uint8_t kMapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    const auto& ip6 = reinterpret_cast<const sockaddr_in6&>(addr).sin6_addr;
    if (std::memcmp(ip6.s6_addr, kMapped, sizeof(kMapped)) != 0) return false;
    std::memcpy(&out, ip6.s6_addr + 12, sizeof(out));
    return true;
  }
#endif
  return false;
}

bool local_request(httpd_req_t* req) {
  sockaddr_storage local{}, peer{};
  uint32_t local_ip = 0, peer_ip = 0;
  socklen_t length = sizeof(local);
  esp_netif_ip_info_t info{};
  auto* ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (!ap || esp_netif_get_ip_info(ap, &info) != ESP_OK ||
      getsockname(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr*>(&local), &length) != 0 ||
      !ipv4_of(local, local_ip) || local_ip != info.ip.addr) return false;
  esp_netif_ip_info_t station{};
  auto* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (sta && esp_netif_get_ip_info(sta, &station) == ESP_OK && station.ip.addr &&
      (station.ip.addr & station.netmask.addr) == (info.ip.addr & station.netmask.addr)) return false;
  length = sizeof(peer);
  if (getpeername(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr*>(&peer), &length) != 0 ||
      !ipv4_of(peer, peer_ip) || (peer_ip & info.netmask.addr) != (info.ip.addr & info.netmask.addr)) return false;
  char host[32], origin[64];
  if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK ||
      (std::strcmp(host, "192.168.4.1") && std::strcmp(host, "192.168.4.1:80"))) return false;
  if (httpd_req_get_hdr_value_len(req, "Origin") &&
      (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
       (std::strcmp(origin, "http://192.168.4.1") && std::strcmp(origin, "http://192.168.4.1:80")))) return false;
  return true;
}

}  // namespace

void Wifi::setup_status(std::string status) {
  std::lock_guard<std::mutex> lock(setup_mutex_);
  setup_state_ = std::move(status);
}

std::string Wifi::start_setup() {
  if (!radio_) return {};
  if (closing_ap_) return {};
#if CONFIG_HG_BOARD_WS_ESP32S3_TOUCH_LCD_4B
  if (settings_http_) return "Open http://" + settings_ip_ + "\nCode: " + settings_pin_ + "\nAvailable for 10 minutes.";
  // When already on Wi-Fi, the owner can open settings from a browser on the
  // same LAN. The on-screen one-time code limits this to a physical visitor.
  if (link_up_ && !http_) return start_lan_settings();
#endif
  if (!http_) {
    esp_netif_ip_info_t station{};
    auto* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (sta && esp_netif_get_ip_info(sta, &station) == ESP_OK && station.ip.addr &&
        (station.ip.addr & station.netmask.addr) == (inet_addr("192.168.4.1") & station.netmask.addr)) return {};
    uint8_t mac[6];
    // The ESP32-P4 has no radio and no SoftAP MAC of its own: esp_read_mac fails there
    // ("mac type is incorrect"). Ask the Wi-Fi coprocessor, then fall back to the base MAC.
    if (esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP) != ESP_OK && esp_wifi_get_mac(WIFI_IF_AP, mac) != ESP_OK &&
        esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK && esp_efuse_mac_get_default(mac) != ESP_OK) {
      ESP_LOGE("hg.wifi", "Wi-Fi setup: no MAC address to name the setup network");
      return {};
    }
    char name[24];
    std::snprintf(name, sizeof(name), "Hermes-%02X%02X", mac[4], mac[5]);
    {
      std::lock_guard<std::mutex> lock(setup_mutex_);
      ap_name_ = name;
      ap_password_ = random_hex(8);
      nonce_ = random_hex(16);
      setup_attempt_ = 0;
      setup_state_ = "ready";
      accepting_setup_ = true;
    }
    wifi_config_t wifi = {};
    std::memcpy(wifi.ap.ssid, ap_name_.data(), ap_name_.size());
    wifi.ap.ssid_len = static_cast<uint8_t>(ap_name_.size());
    std::memcpy(wifi.ap.password, ap_password_.data(), ap_password_.size());
    wifi.ap.authmode = WIFI_AUTH_WPA2_PSK;
    wifi.ap.max_connection = 2;
    wifi.ap.channel = 1;
    wifi.ap.pmf_cfg.capable = true;
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK || esp_wifi_set_config(WIFI_IF_AP, &wifi) != ESP_OK) {
      ESP_LOGE("hg.wifi", "Wi-Fi setup: the access point could not be configured");
      stop_setup(); return {};
    }
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_open_sockets = 3;
    config.recv_wait_timeout = 1;
    config.send_wait_timeout = 3;
    config.lru_purge_enable = true;
    if (httpd_start(&http_, &config) != ESP_OK) { stop_setup(); return {}; }
    for (const auto& route : {std::pair<const char*, httpd_method_t>{"/", HTTP_GET},
                             {"/api/setup", HTTP_GET}, {"/api/setup", HTTP_POST}}) {
      httpd_uri_t uri = {};
      uri.uri = route.first;
      uri.method = route.second;
      uri.handler = &Wifi::setup_http;
      uri.user_ctx = this;
      if (httpd_register_uri_handler(http_, &uri) != ESP_OK) { stop_setup(); return {}; }
    }
    setup_until_ = static_cast<uint32_t>(esp_timer_get_time() / 1000) + 600000;
    close_at_ = 0;
  }
  return "Network: " + ap_name_ + "\nPassword: " + ap_password_ +
         "\nOpen http://192.168.4.1\nAvailable for 10 minutes.";
}

// The temporary network's credentials. Returns empty fields when setup is not
// running, so the setup screen simply shows no code.
hg::WifiSetupAp Wifi::setup_ap() {
  std::lock_guard<std::mutex> lock(setup_mutex_);
  hg::WifiSetupAp ap;
  if (!accepting_setup_) return ap;
  ap.ssid = ap_name_;
  ap.password = ap_password_;
  return ap;
}

void Wifi::stop_setup() {
  if (!radio_) return;
  if (settings_http_) {
    settings_http_ = false;
    if (http_) { httpd_stop(http_); http_ = nullptr; }
    std::lock_guard<std::mutex> lock(setup_mutex_);
    settings_pin_.clear();
    settings_ip_.clear();
    return;
  }
  {
    std::lock_guard<std::mutex> lock(setup_mutex_);
    accepting_setup_ = false;
  }
  if (http_) { httpd_stop(http_); http_ = nullptr; }
  // The HTTP server is gone. Keep retrying in tick() if the radio is slow to switch.
  esp_err_t mode_err = ESP_FAIL;
  for (int attempt = 0; attempt < 3 && mode_err != ESP_OK; ++attempt) {
    if (attempt) vTaskDelay(pdMS_TO_TICKS(100));
    mode_err = esp_wifi_set_mode(WIFI_MODE_STA);
  }
  closing_ap_ = mode_err != ESP_OK;
  if (closing_ap_) {
    retry_close_at_ = static_cast<uint32_t>(esp_timer_get_time() / 1000) + 2000;
    ESP_LOGE("hg.wifi", "Wi-Fi setup: could not leave AP+STA mode (%s); the setup network may stay up",
             esp_err_to_name(mode_err));
  }
  {
    std::lock_guard<std::mutex> lock(setup_mutex_);
    nonce_.clear();
    ap_password_.clear();
    setup_state_.clear();
  }
  close_at_ = 0;
  if (joining_ || save_failed_) {
    save_failed_ = false;
    reconfigure();
  }
}

esp_err_t Wifi::setup_http(httpd_req_t* req) {
  auto* self = static_cast<Wifi*>(req->user_ctx);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(req, "Content-Security-Policy",
                     "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'");
  if (!local_request(req)) return error_response(req, "403 Forbidden", "Open setup from the device's temporary Wi-Fi network");
  if (req->method == HTTP_GET && std::strcmp(req->uri, "/") == 0) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, setup_page);
  }
  if (req->method == HTTP_GET) {
    auto result = hg::json::Value::object();
    {
      std::lock_guard<std::mutex> lock(self->setup_mutex_);
      result.set("nonce", self->nonce_).set("state", self->setup_state_).set("attempt", self->setup_attempt_);
    }
    result.set("ssid", hg::WifiNetworks::read_setting(*self->storage_, "wifi_ssid").value_or(CONFIG_HG_DEFAULT_WIFI_SSID));
    result.set("server", hg::WifiNetworks::read_setting(*self->storage_, "server").value_or(CONFIG_HG_DEFAULT_SERVER_URL));
    if (TailnetLink::supported()) {
      // Whether the board can reach Hermes over a tailnet, as the settings stand; never the key.
      auto tailnet = hg::json::Value::object();
      tailnet.set("on", hg::WifiNetworks::read_setting(*self->storage_, "tailnet").value_or("off") == "on")
          .set("key", !hg::WifiNetworks::read_setting(*self->storage_, "ts_key").value_or("").empty());
      result.set("tailnet", tailnet);
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, result.dump().c_str());
  }
  char type[64];
  if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
      std::strncmp(type, "application/json", 16) != 0 || req->content_len == 0 || req->content_len > 1024)
    return error_response(req, "400 Bad Request", "Send a JSON setup request up to 1024 bytes");
  std::string body(req->content_len, '\0');
  size_t received = 0;
  const int64_t started = esp_timer_get_time();
  while (received < body.size()) {
    if (esp_timer_get_time() - started >= 3000000)
      return error_response(req, "408 Request Timeout", "Request timed out. Try again.");
    int size = httpd_req_recv(req, &body[received], body.size() - received);
    if (size <= 0) return error_response(req, "408 Request Timeout", "Request timed out. Try again.");
    received += static_cast<size_t>(size);
  }
  unsigned attempt;
  hg::WifiCredentials credentials;
  std::string error;
  {
    std::lock_guard<std::mutex> lock(self->setup_mutex_);
    if (!self->accepting_setup_) return error_response(req, "409 Conflict", "Wait for the current connection attempt");
    if (!hg::parse_wifi_setup(body, self->nonce_, credentials, error)) return error_response(req, "400 Bad Request", error);
    if (!events::post(EventType::WifiProvision, &credentials, sizeof(credentials)))
      return error_response(req, "503 Service Unavailable", "Device busy. Try again.");
    self->accepting_setup_ = false;
    self->setup_state_ = "joining";
    // A failed join or save lets a different phone submit before the first polls again.
    attempt = ++self->setup_attempt_;
  }
  auto result = hg::json::Value::object();
  result.set("state", "joining").set("attempt", attempt);
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, result.dump().c_str());
}

#if CONFIG_HG_BOARD_WS_ESP32S3_TOUCH_LCD_4B
namespace {

bool lan_request(httpd_req_t* req, const std::string& ip) {
  sockaddr_storage local{}, peer{};
  uint32_t local_ip = 0, peer_ip = 0;
  socklen_t len = sizeof(local);
  esp_netif_ip_info_t station{};
  auto* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (!sta || esp_netif_get_ip_info(sta, &station) != ESP_OK || !station.ip.addr ||
      getsockname(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr*>(&local), &len) != 0 ||
      !ipv4_of(local, local_ip) || local_ip != station.ip.addr) return false;
  len = sizeof(peer);
  if (getpeername(httpd_req_to_sockfd(req), reinterpret_cast<sockaddr*>(&peer), &len) != 0 ||
      !ipv4_of(peer, peer_ip) || (peer_ip & station.netmask.addr) != (station.ip.addr & station.netmask.addr)) return false;
  char host[64], origin[96];
  const std::string expected = "http://" + ip;
  if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK ||
      (ip != host && ip + ":80" != host)) return false;
  if (httpd_req_get_hdr_value_len(req, "Origin") &&
      (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
       (expected != origin && expected + ":80" != origin))) return false;
  return true;
}

bool allowed_setting(std::string_view key) {
  for (const char* allowed : {"server", "name", "face_style", "agent_face", "animation", "battery_display", "brightness",
                              "screen_timeout", "talk_mode", "touch_talk", "touch_wake", "wake_talk", "double_home", "pwr_short", "volume"})
    if (key == allowed) return true;
  return false;
}

std::string app_command(const std::string& line) {
  ConsoleRequest* request = ConsoleRequest::create();
  const bool posted = events::post(EventType::Console, line.data(), line.size(), 0, request);
  if (!posted) request->release();
  const std::string reply = posted && request->wait(3000) ? request->reply() : "@error device busy";
  request->release();
  return reply;
}

bool valid_machines(const hg::json::Value& list) {
  if (!list.is_array() || list.size() > 4) return false;
  for (const auto& item : list.elements()) {
    if (!item.is_object() || !item["name"].is_string() || !item["url"].is_string()) return false;
    const std::string& name = item["name"].as_string();
    if (name.empty() || name.size() > 24 || !hg::valid_server_url(item["url"].as_string())) return false;
    for (unsigned char c : name) if (c < 0x20 || c == 0x7f) return false;
  }
  return true;
}

}  // namespace

std::string Wifi::start_lan_settings() {
  esp_netif_ip_info_t station{};
  auto* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (!sta || esp_netif_get_ip_info(sta, &station) != ESP_OK || !station.ip.addr) return {};
  char ip[INET_ADDRSTRLEN] = {};
  if (!inet_ntop(AF_INET, &station.ip.addr, ip, sizeof(ip))) return {};
  {
    std::lock_guard<std::mutex> lock(setup_mutex_);
    settings_pin_ = random_settings_code();
    settings_ip_ = ip;
  }
  settings_http_ = true;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  config.max_open_sockets = 3;
  config.recv_wait_timeout = 1;
  config.send_wait_timeout = 3;
  config.lru_purge_enable = true;
  if (httpd_start(&http_, &config) != ESP_OK) { stop_setup(); return {}; }
  for (const auto& route : {std::pair<const char*, httpd_method_t>{"/", HTTP_GET},
                           {"/api/settings", HTTP_GET}, {"/api/settings", HTTP_POST}}) {
    httpd_uri_t uri = {};
    uri.uri = route.first;
    uri.method = route.second;
    uri.handler = &Wifi::settings_http;
    uri.user_ctx = this;
    if (httpd_register_uri_handler(http_, &uri) != ESP_OK) { stop_setup(); return {}; }
  }
  setup_until_ = static_cast<uint32_t>(esp_timer_get_time() / 1000) + 600000;
  close_at_ = 0;
  return "Open http://" + settings_ip_ + "\nCode: " + settings_pin_ + "\nAvailable for 10 minutes.";
}

esp_err_t Wifi::settings_http(httpd_req_t* req) {
  auto* self = static_cast<Wifi*>(req->user_ctx);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(req, "Content-Security-Policy",
                     "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'");
  std::string pin, ip;
  {
    std::lock_guard<std::mutex> lock(self->setup_mutex_);
    pin = self->settings_pin_;
    ip = self->settings_ip_;
  }
  if (pin.empty() || !lan_request(req, ip)) return error_response(req, "403 Forbidden", "Open this page from the gadget's Wi-Fi network");
  if (req->method == HTTP_GET && std::strcmp(req->uri, "/") == 0) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, lan_settings_page);
  }
  char code[32] = {};
  if (httpd_req_get_hdr_value_str(req, "X-Gadget-Code", code, sizeof(code)) != ESP_OK || pin != code)
    return error_response(req, "403 Forbidden", "Check the code on the gadget's screen");
  if (req->method == HTTP_GET) {
    hg::json::Value result = hg::json::Value::object();
    result.set("server", hg::WifiNetworks::read_setting(*self->storage_, "server").value_or(""));
    hg::json::Value settings = hg::json::Value::object();
    for (const char* key : {"name", "face_style", "agent_face", "animation", "battery_display", "brightness",
                            "screen_timeout", "talk_mode", "touch_talk", "touch_wake", "wake_talk", "double_home", "pwr_short", "volume"})
      settings.set(key, hg::WifiNetworks::read_setting(*self->storage_, key).value_or(""));
    result.set("settings", settings);
    hg::json::Value machines;
    const std::string saved = self->storage_->get("machines").value_or("[]");
    if (!hg::json::parse(saved, machines, nullptr, 4) || !valid_machines(machines)) machines = hg::json::Value::array();
    result.set("machines", machines);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, result.dump().c_str());
  }
  char type[64] = {};
  if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
      std::strncmp(type, "application/json", 16) != 0 || req->content_len == 0 || req->content_len > 1600)
    return error_response(req, "400 Bad Request", "Send a JSON request up to 1600 bytes");
  std::string body(req->content_len, '\0');
  size_t received = 0;
  const int64_t started = esp_timer_get_time();
  while (received < body.size()) {
    if (esp_timer_get_time() - started >= 3000000) return error_response(req, "408 Request Timeout", "Request timed out");
    const int n = httpd_req_recv(req, &body[received], body.size() - received);
    if (n <= 0) return error_response(req, "408 Request Timeout", "Request timed out");
    received += static_cast<size_t>(n);
  }
  hg::json::Value form;
  if (!hg::json::parse(body, form, nullptr, 4) || !form.is_object())
    return error_response(req, "400 Bad Request", "Invalid request");
  const std::string action = form["action"].as_string();
  if (action == "machines") {
    const hg::json::Value& list = form["machines"];
    if (!valid_machines(list)) return error_response(req, "400 Bad Request", "Use up to four named Gadget URLs");
    if (!self->storage_->set("machines", list.dump())) return error_response(req, "500 Internal Server Error", "Could not save machines");
  } else if (action == "setting" || action == "connect") {
    std::string key, value;
    if (action == "setting") {
      key = form["key"].as_string();
      value = form["value"].as_string();
      if (!allowed_setting(key) || value.size() > 200) return error_response(req, "400 Bad Request", "Unknown setting");
    } else {
      hg::json::Value machines;
      const std::string saved = self->storage_->get("machines").value_or("[]");
      if (!hg::json::parse(saved, machines, nullptr, 4) || !valid_machines(machines) ||
          form["index"].as_int(-1) < 0 || static_cast<size_t>(form["index"].as_int()) >= machines.size())
        return error_response(req, "400 Bad Request", "Unknown machine");
      key = "server";
      value = machines[static_cast<size_t>(form["index"].as_int())]["url"].as_string();
    }
    if (key == "server" && !hg::valid_server_url(value))
      return error_response(req, "400 Bad Request", "Enter a ws:// or wss:// Gadget URL");
    for (unsigned char c : value) if (c < 0x20 || c == 0x7f) return error_response(req, "400 Bad Request", "Invalid setting value");
    const std::string answer = app_command("set " + key + " " + value);
    if (answer.rfind("@ok ", 0) != 0) return error_response(req, "400 Bad Request", answer);
  } else return error_response(req, "400 Bad Request", "Unknown action");
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, "{\"ok\":true}");
}
#endif  // CONFIG_HG_BOARD_WS_ESP32S3_TOUCH_LCD_4B

}  // namespace hgp
