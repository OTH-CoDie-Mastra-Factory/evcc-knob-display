#include "evcc_parse.h"

#include <cstring>

namespace {
float num(JsonVariantConst v) { return v.is<float>() ? v.as<float>() : NAN; }

// "2023-03-05T07:00:00Z" -> "07:00". evcc's zero time ("0001-01-01T00:00:00Z") means "no plan".
std::string hhmmFromIso(const char *iso) {
  if (!iso) return "";
  if (!strncmp(iso, "0001-01-01", 10)) return "";
  const char *t = strchr(iso, 'T');
  if (!t || !t[1] || !t[2] || !t[3] || !t[4]) return "";
  return std::string(t + 1, t + 6);  // "HH:MM"
}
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

  next.homeW = num(root["homePower"]);
  // Newer evcc reports grid power as grid.power instead of gridPower.
  JsonObjectConst grid = root["grid"];
  next.gridW = !grid.isNull() ? num(grid["power"]) : num(root["gridPower"]);
  next.vehicleName = lp["vehicleTitle"] | "";
  next.socKnown = !(next.connected && lp["vehicleSoc"].isNull());
  next.limitPct = lp["limitSoc"].is<int>() ? lp["limitSoc"].as<int>() : -1;
  next.limitKwh = lp["limitEnergy"].is<float>() ? (int)lp["limitEnergy"].as<float>() : -1;
  next.targetPct = lp["effectivePlanSoc"].is<int>() ? lp["effectivePlanSoc"].as<int>() : -1;
  next.targetKwh = lp["planEnergy"].is<float>() ? (int)lp["planEnergy"].as<float>() : -1;
  const char *planTimeIso = lp["effectivePlanTime"].is<const char *>()
                                 ? lp["effectivePlanTime"].as<const char *>()
                                 : (lp["planTime"].is<const char *>() ? lp["planTime"].as<const char *>() : "");
  next.departure = hhmmFromIso(planTimeIso);
  next.planWindow = "";  // evcc's /api/state has no cheapest-window field; left blank until confirmed
  next.hasPlan = !next.departure.empty();

  next.valid = true;
  return next;
}

std::string modeRequestPath(const Config &cfg, int mode) {
  if (mode < 0 || mode >= MODE_COUNT) return "";
  return "/api/loadpoints/" + std::to_string((int)cfg.loadpoint) + "/mode/" + cfg.modeApi[mode];
}

std::string limitRequestPath(const Config &cfg, int value, bool socKnown) {
  if (value < 0) return "";
  std::string base = "/api/loadpoints/" + std::to_string((int)cfg.loadpoint) + "/";
  return socKnown ? base + "limitsoc/" + std::to_string(value)
                   : base + "limitenergy/" + std::to_string(value);
}
