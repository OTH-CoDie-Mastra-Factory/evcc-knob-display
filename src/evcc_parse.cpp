#include "evcc_parse.h"

#include <cstring>

namespace {
float num(JsonVariantConst v) { return v.is<float>() ? v.as<float>() : NAN; }
}  // namespace

int modeIndex(const char *apiName, const Config &cfg) {
  if (!apiName) return -1;
  for (int i = 0; i < MODE_COUNT; i++)
    if (cfg.modeApi[i] == apiName) return i;
  // older evcc: pv and minpv are the solar modes
  if (!strcmp(apiName, "pv") || !strcmp(apiName, "minpv")) return MODE_SMART;
  return -1;
}

EvccState parseEvccState(const JsonDocument &doc, const Config &cfg) {
  EvccState next;
  if (doc.isNull()) {
    next.error = "empty or malformed JSON";
    return next;
  }

  // evcc before 0.200 wraps the state in "result"
  JsonObjectConst root = doc["result"].is<JsonObjectConst>() ? doc["result"].as<JsonObjectConst>()
                                                               : doc.as<JsonObjectConst>();
  if (root.isNull()) {
    next.error = "empty or malformed JSON";
    return next;
  }

  next.pvW = num(root["pvPower"]);
  JsonObjectConst batt = root["battery"];
  next.battSoc = !batt.isNull() ? num(batt["soc"]) : num(root["batterySoc"]);
  next.battW = !batt.isNull() ? num(batt["power"]) : num(root["batteryPower"]);

  JsonArrayConst lps = root["loadpoints"];
  int idx = cfg.loadpoint - 1;
  if (idx < 0 || idx >= (int)lps.size()) {
    next.error = "loadpoint " + std::to_string(cfg.loadpoint) + " not found";
    return next;
  }

  JsonObjectConst lp = lps[idx];
  next.chargeW = num(lp["chargePower"]);
  next.charging = lp["charging"] | false;
  next.connected = lp["connected"] | false;
  next.phases = lp["phasesActive"] | 0;
  next.carSoc = next.connected ? num(lp["vehicleSoc"]) : NAN;
  next.mode = modeIndex(lp["mode"] | "", cfg);
  next.valid = true;
  return next;
}

std::string modeRequestPath(const Config &cfg, int mode) {
  if (mode < 0 || mode >= MODE_COUNT) return "";
  return "/api/loadpoints/" + std::to_string((int)cfg.loadpoint) + "/mode/" + cfg.modeApi[mode];
}
