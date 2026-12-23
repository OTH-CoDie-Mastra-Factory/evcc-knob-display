#include "evcc_parse.h"

#include <cstdio>
#include <cstring>
#include <ctime>

namespace {
float num(JsonVariantConst v) { return v.is<float>() ? v.as<float>() : NAN; }

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's days_from_civil).
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

// RFC 3339 time from evcc ("2023-03-05T06:00:00Z" or "...+01:00") -> epoch seconds.
// evcc's zero time ("0001-01-01T00:00:00Z") means "none": 0, as does anything unparsable.
time_t epochFromIso(const char *iso) {
  if (!iso || !strncmp(iso, "0001-01-01", 10)) return 0;
  int y, mo, d, h, mi, s, n = 0;
  if (sscanf(iso, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &s, &n) != 6) return 0;
  const char *rest = iso + n;
  while (*rest == '.' || (*rest >= '0' && *rest <= '9')) rest++;  // fractional seconds
  long offset = 0;
  if (*rest == '+' || *rest == '-') {
    int oh = 0, om = 0;
    if (sscanf(rest + 1, "%2d:%2d", &oh, &om) < 1) return 0;
    offset = (*rest == '-' ? -1 : 1) * (oh * 3600L + om * 60L);
  } else if (*rest != 'Z') {
    return 0;
  }
  return (time_t)(daysFromCivil(y, mo, d) * 86400L + h * 3600L + mi * 60L + s - offset);
}

// Epoch seconds -> local "HH:MM", using the TZ environment variable; 0 -> "".
std::string hhmm(time_t t) {
  if (!t) return "";
  struct tm local;
  if (!localtime_r(&t, &local)) return "";
  char buf[6];
  snprintf(buf, sizeof buf, "%02d:%02d", local.tm_hour, local.tm_min);
  return buf;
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

  next.loadpoint = cfg.loadpoint;
  JsonArrayConst lps = root["loadpoints"];
  for (JsonObjectConst l : lps) {
    const char *title = l["title"] | "";
    next.lpTitles.push_back(*title ? title : "Ladepunkt " + std::to_string(next.lpTitles.size() + 1));
  }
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
  next.lpTitle = lp["title"] | "";
  // limitSoc 0 means "no loadpoint limit": evcc then applies the vehicle's, as effectiveLimitSoc.
  int limitSoc = lp["limitSoc"] | 0;
  next.limitPct = limitSoc > 0 ? limitSoc
                  : lp["effectiveLimitSoc"].is<int>() ? lp["effectiveLimitSoc"].as<int>() : -1;
  next.limitKwh = lp["limitEnergy"].is<float>() ? (int)lp["limitEnergy"].as<float>() : -1;
  next.targetPct = lp["effectivePlanSoc"].is<int>() ? lp["effectivePlanSoc"].as<int>() : -1;
  next.targetKwh = lp["planEnergy"].is<float>() ? (int)lp["planEnergy"].as<float>() : -1;
  const char *planTimeIso = lp["effectivePlanTime"].is<const char *>()
                                 ? lp["effectivePlanTime"].as<const char *>()
                                 : (lp["planTime"].is<const char *>() ? lp["planTime"].as<const char *>() : "");
  next.departure = hhmm(epochFromIso(planTimeIso));
  next.hasPlan = !next.departure.empty();
  // evcc's projected charge window, as andig/evcc-knob: colours the Plan ring and is shown as text.
  next.planFrom = (uint32_t)epochFromIso(lp["planProjectedStart"] | "");
  next.planTo = (uint32_t)epochFromIso(lp["planProjectedEnd"] | "");
  if (next.planFrom && next.planTo) next.planWindow = hhmm(next.planFrom) + "-" + hhmm(next.planTo);

  next.valid = true;
  return next;
}

int parseForecastHours(const JsonDocument &doc, PlanHour out[PLAN_FORECAST_HOURS]) {
  int n = 0;
  for (JsonArrayConst h : doc.as<JsonArrayConst>()) {
    if (n == PLAN_FORECAST_HOURS) break;
    if (!h[0].is<uint32_t>() || !h[1].is<float>()) continue;
    out[n++] = {h[0].as<uint32_t>(), h[1].as<float>()};
  }
  return n;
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
