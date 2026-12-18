#include "config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace {
bool hasScheme(const std::string &s) {
  return s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0;
}
}  // namespace

std::string normalizeBaseUrl(std::string url) {
  auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  url.erase(url.begin(), std::find_if(url.begin(), url.end(), notSpace));
  url.erase(std::find_if(url.rbegin(), url.rend(), notSpace).base(), url.end());
  auto hash = url.find('#');
  if (hash != std::string::npos) url.erase(hash);
  while (!url.empty() && url.back() == '/') url.pop_back();
  if (!url.empty() && !hasScheme(url)) url = "http://" + url;
  return url;
}

bool isValidLoadpoint(const Config &cfg, int lpCount) {
  return cfg.loadpoint >= 1 && cfg.loadpoint <= lpCount;
}

bool parseWakeMinutes(const std::string &s, uint16_t &outMinutes) {
  if (s.empty()) return false;
  for (char c : s) {
    if (!std::isdigit(static_cast<unsigned char>(c))) return false;
  }
  long value = std::strtol(s.c_str(), nullptr, 10);
  if (value < 1 || value > 1440) return false;
  outMinutes = static_cast<uint16_t>(value);
  return true;
}

#ifdef HAS_SECRETS_H
#include "secrets.h"

#ifndef EVCC_PASSWORD
#define EVCC_PASSWORD ""
#endif
#ifndef EVCC_TOKEN
#define EVCC_TOKEN ""
#endif

Config configFromSecrets() {
  Config cfg;
  cfg.wifiSsid = WIFI_SSID;
  cfg.wifiPass = WIFI_PASS;
  cfg.evccUrl = normalizeBaseUrl(EVCC_URL);
  cfg.loadpoint = EVCC_LOADPOINT;
  cfg.evccPass = EVCC_PASSWORD;
  cfg.evccToken = EVCC_TOKEN;
  return cfg;
}
#endif
