// Krups EA872 – panel <-> main board bus: pass-through, command injection, full drink menu and "headless" brewing.
// Frame: 02 | LEN | data... | SEQ | CRC16 hi lo
//   LEN counts itself (total frame length = LEN + 1), CRC-16/XMODEM over 02..SEQ, big-endian.
// The panel is the master: it sends a frame every 100 ms (heartbeat 02 06 0F EF SEQ) and the board answers
// every frame with a status frame carrying the same SEQ.
#pragma once
#include "esphome.h"
#include <map>
#include <set>
#include <vector>
#include <initializer_list>
namespace kb {
static esphome::HighFrequencyLoopRequester hf;        // no loop pauses -> ~3 ms forwarding latency
static const char *NAMES[2] = {"BOARD", "PANEL"};     // 0 = board->panel (status), 1 = panel->board (commands)
static std::vector<uint8_t> buf[2];
static std::map<uint32_t, uint32_t> last[2];
static std::set<uint32_t> bad_seen[2];
static uint32_t ok[2] = {0, 0}, bad[2] = {0, 0};
static uint32_t board_rx_t = 0;                       // last bytes of any kind from the board
static uint32_t prog_t = 0, idle_t = 0, rinse_t = 0, cont_t = 0;
static uint8_t st_step = 0, st_progress = 0, st_ml = 0;    // program frame: step, progress %, dispensed ml
static uint8_t st_rinse_pct = 0, st_rinse_type = 0;        // rinse frame 02 0C 03 TT STEP 00 00 PCT …
static uint8_t st_cont = 0;                                // idle frame 02 0C 01 XX: bit0 water OK, bit1 trays OK
static std::vector<uint8_t> last_drink;                    // last drink command (from HA or from the panel)

inline uint16_t crc16(const uint8_t *d, size_t n) {
  uint16_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= (uint16_t) d[i] << 8;
    for (int k = 0; k < 8; k++) c = (c & 0x8000) ? (c << 1) ^ 0x1021 : (c << 1);
  }
  return c;
}
inline uint32_t fnv(const uint8_t *d, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 16777619u; }
  return h ^ (uint32_t) n;
}
inline void hex(const char *tag, int line, const uint8_t *d, size_t n) {
  std::string s; char t[4];
  for (size_t i = 0; i < n && i < 48; i++) { snprintf(t, sizeof(t), "%02X ", d[i]); s += t; }
  ESP_LOGI("krups", "%s %s: %s", NAMES[line], tag, s.c_str());
}

// ---------- decoding / logging (logs a frame only when its content without SEQ/CRC changes) ----------
inline void parse(int line) {
  auto &b = buf[line];
  while (true) {
    size_t i = 0;
    while (i < b.size() && b[i] != 0x02) i++;
    if (i) b.erase(b.begin(), b.begin() + i);
    if (b.size() < 2) return;
    size_t len = b[1];
    if (len < 4 || len > 40) { b.erase(b.begin()); continue; }
    size_t total = len + 1;
    if (b.size() < total) return;
    const uint8_t *f = b.data();
    uint16_t want = ((uint16_t) f[total - 2] << 8) | f[total - 1];
    if (crc16(f, total - 2) == want) {
      ok[line]++;
      uint32_t now = millis();
      if (line == 0 && f[2] == 0x02 && total >= 16) { prog_t = now; st_step = f[4]; st_progress = f[7]; st_ml = f[10]; }
      if (line == 0 && f[2] == 0x01) idle_t = now;
      if (line == 0 && f[1] == 0x0C && f[2] == 0x01) { st_cont = f[3]; cont_t = now; }
      if (line == 0 && f[1] == 0x0C && f[2] == 0x03) { rinse_t = now; st_rinse_type = f[3]; st_rinse_pct = f[7] > 100 ? 100 : f[7]; }
      if (line == 1 && total >= 8 && (f[1] == 0x0A || f[1] == 0x0B || f[1] == 0x0C) && f[3] == 0x00) last_drink.assign(f + 2, f + total - 3);
      uint32_t key = (uint32_t) f[1] << 8 | f[2];
      uint32_t h = fnv(f, total - 3);
      auto it = last[line].find(key);
      if (it == last[line].end() || it->second != h) { last[line][key] = h; hex("ok ", line, f, total); }
      b.erase(b.begin(), b.begin() + total);
    } else {
      bad[line]++;
      uint32_t h = fnv(f, total - 3);
      if (bad_seen[line].size() > 300) bad_seen[line].clear();
      if (bad_seen[line].insert(h).second) hex("bad", line, f, total);
      b.erase(b.begin());
    }
  }
}
inline void feed(int line, const std::vector<uint8_t> &d) {
  if (line == 0) board_rx_t = millis();
  auto &b = buf[line];
  b.insert(b.end(), d.begin(), d.end());
  if (b.size() > 256) b.erase(b.begin(), b.end() - 64);
  parse(line);
}

// ---------- command injection ----------
// pending = command data (bytes between LEN and SEQ), e.g. power off = 0D 00.
// It replaces the next panel heartbeat and reuses its SEQ, so the board never sees a gap.
static std::vector<uint8_t> pending;
static uint8_t last_seq = 0;
static uint32_t panel_rx_t = 0, injected = 0;
inline void send_frame(esphome::uart::UARTComponent *u, const std::vector<uint8_t> &d, uint8_t seq, bool log = true) {
  std::vector<uint8_t> f; f.push_back(0x02); f.push_back((uint8_t) (d.size() + 4));
  f.insert(f.end(), d.begin(), d.end()); f.push_back(seq);
  uint16_t c = crc16(f.data(), f.size()); f.push_back(c >> 8); f.push_back(c & 0xFF);
  u->write_array(f.data(), f.size());
  if (log) hex("TX ", 1, f.data(), f.size());
}
inline void send_pending(esphome::uart::UARTComponent *u, uint8_t seq) { send_frame(u, pending, seq); pending.clear(); injected++; }
inline void forward(esphome::uart::UARTComponent *u, const std::vector<uint8_t> &b, bool pass) {
  panel_rx_t = millis();
  if (b.size() >= 7 && b[0] == 0x02 && b[1] >= 6 && b.size() > b[1]) last_seq = b[b[1] - 2];
  if (!pass) return;
  if (!pending.empty() && b.size() >= 7 && b[0] == 0x02 && b[1] == 0x06 && b[2] == 0x0F && b[3] == 0xEF) {
    send_pending(u, b[4]);                                     // our command instead of the heartbeat, same SEQ
    if (b.size() > 7) u->write_array(b.data() + 7, b.size() - 7);
    return;
  }
  u->write_array(b.data(), b.size());
}
inline void idle_check(esphome::uart::UARTComponent *u) {
  if (!pending.empty() && millis() - panel_rx_t > 500) send_pending(u, (uint8_t) (last_seq + 1));
}
inline void queue(std::initializer_list<uint8_t> d) { pending.assign(d); }
inline void queue_hex(const std::string &s) {
  std::vector<uint8_t> v; unsigned x; const char *p = s.c_str(); int n;
  while (sscanf(p, "%2x%n", &x, &n) == 1) { v.push_back((uint8_t) x); p += n; while (*p == ' ') p++; }
  if (v.empty() || v.size() > 30) { ESP_LOGW("krups", "invalid hex command"); return; }
  pending = v; ESP_LOGI("krups", "raw command queued (%u bytes)", (unsigned) v.size());
}

// ---------- power on from standby + headless mode ----------
// In standby the board ignores everything except a wake-up: heartbeat SEQ 00 repeated until it answers.
// The display stays dark (only a touch wakes it), so the ESP keeps polling the board itself ("headless").
static int wake_state = -1;            // -1 idle, 0 waiting for the board, 1 send hb 01, 2 send power on
static uint32_t wake_t0 = 0, wake_next = 0;
static bool headless = false;
static uint8_t hl_seq = 0;
static int hl_step = 0, hl_off = 0;
static uint32_t hl_start = 0, hl_next = 0, hl_last_cmd = 0;
static const uint32_t HL_AUTO_OFF_MS = 30UL * 60UL * 1000UL;   // safety: switch off after 30 min without a command
inline void tick(esphome::uart::UARTComponent *u) {
  uint32_t now = millis();
  if (wake_state >= 0) {
    if (now < wake_next) return;
    if (panel_rx_t > wake_t0) { ESP_LOGI("krups", "panel woke up – it takes over"); wake_state = -1; return; }
    if (wake_state == 0) {
      if (board_rx_t > wake_t0) { wake_state = 1; ESP_LOGI("krups", "board answered after %u ms", (unsigned) (board_rx_t - wake_t0)); }
      else if (now - wake_t0 > 3000) { ESP_LOGW("krups", "board did not answer within 3 s"); wake_state = -1; return; }
      else { send_frame(u, {0x0F, 0xEF}, 0x00); wake_next = now + 190; return; }
    }
    if (wake_state == 1) { send_frame(u, {0x0F, 0xEF}, 0x01); wake_state = 2; wake_next = now + 100; return; }
    if (wake_state == 2) {
      send_frame(u, {0x0E, 0x00}, 0x02); wake_state = -1;
      headless = true; hl_seq = 3; hl_step = 0; hl_off = 0; hl_start = now; hl_last_cmd = now; hl_next = now + 100;
      ESP_LOGI("krups", "power on sent – headless mode");
      return;
    }
  }
  if (!headless) return;
  if (panel_rx_t > hl_start) { headless = false; ESP_LOGI("krups", "display touched – panel takes over"); return; }
  if (now < hl_next) return;
  hl_next = now + 100;
  uint8_t s = hl_seq++;
  if (hl_off == 1) { send_frame(u, {0x16, 0x50, 0x64, 0x50}, s); headless = false; hl_off = 0; ESP_LOGI("krups", "switched off – headless mode end"); }
  else if (hl_step == 1) send_frame(u, {0x16, 0x50, 0x64, 0x50}, s);   // same as the panel after power on
  else if (hl_step == 30) send_frame(u, {0x18, 0x00, 0x36}, s);        // queries the panel sends after ~3 s
  else if (hl_step == 31) send_frame(u, {0x18, 0x00, 0xA2}, s);
  else if (hl_step == 32) send_frame(u, {0x18, 0x00, 0xA7}, s);
  else if (!pending.empty()) {
    bool off = pending.size() == 2 && pending[0] == 0x0D;
    send_pending(u, s); hl_last_cmd = now;
    if (off) hl_off = 1;
  }
  else if (now - hl_last_cmd > HL_AUTO_OFF_MS) { ESP_LOGW("krups", "30 min without a command – switching off"); pending = {0x0D, 0x00}; send_pending(u, s); hl_off = 1; }
  else send_frame(u, {0x0F, 0xEF}, s, false);
  hl_step++;
}
inline void power_on() {
  if (millis() - panel_rx_t < 500) { queue({0x0E, 0x00}); return; }   // display awake -> normal command
  wake_state = 0; wake_t0 = millis(); wake_next = 0;
  ESP_LOGI("krups", "power on from standby");
}

// ---------- drink menu (same drinks and ranges as the display) ----------
// 0 Ristretto, 1 Espresso, 2 Lungo, 3 Coffee, 4 Doppio, 5 Americano, 6 Cappuccino, 7 Caffe Latte, 8 Latte Macchiato, 9 Milk Foam, 10 Hot Water
static const char *DRINKS[11] = {"Ristretto", "Espresso", "Lungo", "Coffee", "Doppio", "Americano", "Cappuccino",
                                 "Caffe Latte", "Latte Macchiato", "Milk Foam", "Hot Water"};
static const int DR_MIN[11]  = {20, 40, 70, 80, 40, 90, 0, 0, 0, 0, 20};
static const int DR_MAX[11]  = {40, 70, 100, 180, 140, 150, 0, 0, 0, 0, 250};
static const int DR_STEP[11] = {5, 10, 10, 10, 10, 10, 0, 0, 0, 0, 10};
inline int drink_index(const std::string &n) {
  for (int i = 0; i < 11; i++) if (n == DRINKS[i]) return i;
  return 10;
}
inline int clamp_ml(int d, int ml) {
  if (DR_STEP[d] == 0) return ml;
  if (ml < DR_MIN[d]) ml = DR_MIN[d]; if (ml > DR_MAX[d]) ml = DR_MAX[d];
  return DR_MIN[d] + ((ml - DR_MIN[d] + DR_STEP[d] / 2) / DR_STEP[d]) * DR_STEP[d];
}
// strength 0..2 = 1..3 beans, size 0..2 = M/L/XL
inline std::vector<uint8_t> drink_cmd(int d, int strength, int ml, int size) {
  uint8_t s = (uint8_t) (strength < 0 ? 0 : (strength > 2 ? 2 : strength));
  int v = size < 0 ? 0 : (size > 2 ? 2 : size);
  ml = clamp_ml(d, ml);
  // milk drinks: coffee ml / milk value per size. Verified: Macchiato M/L/XL, Cappuccino L, Latte L, Foam L.
  static const uint8_t COFFEE[3] = {40, 60, 80};
  static const uint8_t CAP[3] = {12, 15, 22}, LAT[3] = {24, 30, 43}, MAC[3] = {20, 25, 36}, FOAM[3] = {17, 21, 30};
  switch (d) {
    case 0: case 1: case 2: case 3: return {0x00, 0x00, 0x00, (uint8_t) ml, s, 0x00};
    case 4: return {0x00, 0x00, 0x00, (uint8_t) (ml / 2), s, 0x02};                     // doppio = 2 shots of ml/2
    case 5: { int c = (ml + 1) / 3; return {0x14, 0x00, 0x00, (uint8_t) c, s, 0x00, (uint8_t) (ml - c), 0x02}; }
    case 6: return {0x01, 0x00, 0x00, COFFEE[v], s, CAP[v], 0x00};
    case 7: return {0x12, 0x00, 0x00, COFFEE[v], s, LAT[v], 0x00};
    case 8: return {0x01, 0x00, 0x00, COFFEE[v], s, MAC[v], 0x00};
    case 9: return {0x03, 0x00, FOAM[v]};
    default: return {0x02, 0x00, 0x00, (uint8_t) ml, 0x04, 0x00, 0x00, 0x00, 0x68};    // hot water
  }
}

// ---------- brew from HA (also with the display dark), optionally switch off afterwards ----------
static int brew_state = 0;            // 0 idle, 1 waking up, 2 waiting until ready, 3 waiting for start, 4 waiting for end
static bool brew_off = true;
static uint32_t brew_t = 0;
static std::vector<uint8_t> brew_cmd;
inline void brew(const std::vector<uint8_t> &cmd, bool off_after) {
  brew_cmd = cmd; brew_off = off_after; brew_t = millis();
  if (millis() - panel_rx_t < 500 || headless) brew_state = 2;
  else { power_on(); brew_state = 1; }
}
inline void brew_selected(const std::string &drink, int strength, int ml, int size, bool off_after) {
  int d = drink_index(drink);
  auto c = drink_cmd(d, strength, ml, size);
  last_drink = c;
  ESP_LOGI("krups", "brew: %s, strength %d, %d ml, size %d", drink.c_str(), strength + 1, clamp_ml(d, ml), size);
  brew(c, off_after);
}
inline void stop_drink() {
  brew_state = 0;   // a cancelled drink is not switched off automatically
  if (!last_drink.empty() && (last_drink[0] == 0x01 || last_drink[0] == 0x12) && last_drink.size() >= 7 && millis() - prog_t < 3000) {
    std::vector<uint8_t> c = last_drink; c[1] = 0x01; c[5] = 0x00; pending = c;   // this is how the panel cancels a milk drink
  } else pending = {0x0B};
  ESP_LOGI("krups", "stop");
}
inline void milk_rinse() { pending = {0x08, 0x00, 0x01}; ESP_LOGI("krups", "milk rinse"); }
inline void brew_tick() {
  uint32_t now = millis();
  switch (brew_state) {
    case 1:
      if (headless || (now - panel_rx_t < 300 && wake_state < 0)) { brew_state = 2; brew_t = now; }
      else if (wake_state < 0 && now - brew_t > 5000) { ESP_LOGW("krups", "brew: power on failed"); brew_state = 0; }
      break;
    case 2:   // ready = 5 s since start, 3 s without a program (rinse/heating finished) and the board reports idle
      if (now - brew_t > 5000 && now - prog_t > 3000 && now - idle_t < 1000) { pending = brew_cmd; brew_state = 3; brew_t = now; }
      else if (now - brew_t > 300000) { ESP_LOGW("krups", "brew: machine not ready within 5 min"); brew_state = 0; }
      break;
    case 3:
      if (prog_t > brew_t) brew_state = 4;
      else if (now - brew_t > 15000) { ESP_LOGW("krups", "brew: board did not start the program"); brew_state = 0; }
      break;
    case 4:   // end = 5 s without program frames
      if (now - prog_t > 5000) {
        ESP_LOGI("krups", "brew: done%s", brew_off ? " – switching off" : "");
        if (brew_off) pending = {0x0D, 0x00};
        brew_state = 0;
      }
      break;
  }
}

// ---------- state for Home Assistant ----------
inline bool rinsing() { return rinse_t && millis() - rinse_t < 2000; }
inline bool program_running() { return millis() - prog_t < 2000; }
inline std::string state() {
  uint32_t now = millis();
  if (now - board_rx_t > 3000) return "Off";
  if (rinsing()) return st_rinse_type == 0x06 ? "Milk rinse" : "Rinsing";
  if (program_running()) {
    switch (st_step) {
      case 0x00: return "Preparing";
      case 0x01: return "Grinding";
      case 0x02: return "Tamping";
      case 0x03: return "Pre-brewing";
      case 0x04: case 0x05: return "Dispensing";
      case 0x09: case 0x0B: return "Finishing";
      case 0x0A: return "Ejecting grounds";
      case 0x0C: return "Cancelled";
    }
    char b[24]; snprintf(b, sizeof(b), "Program (step %02X)", st_step); return b;
  }
  if (now - prog_t < 15000) return "Done";
  return "Ready";
}
inline std::string containers() {
  if (millis() - board_rx_t > 3000 || cont_t == 0 || millis() - cont_t > 10000) return "Off";
  switch (st_cont) {   // bit0 = water tank OK, bit1 = drip tray + grounds container OK
    case 0x03: return "OK";
    case 0x02: return "Fill water tank";
    case 0x01: return "Empty trays";
    case 0x00: return "Fill water and empty trays";
  }
  char b[16]; snprintf(b, sizeof(b), "Code %02X", st_cont); return b;
}
inline float progress() {
  if (rinsing()) return st_rinse_pct;
  if (!program_running()) return 0;
  return st_progress > 100 ? 100 : st_progress;
}
inline float dispensed() {
  if (!program_running() || (st_step != 0x04 && st_step != 0x05 && st_step != 0x09)) return 0;
  return st_ml;
}
inline void reset_log() { for (int l = 0; l < 2; l++) { last[l].clear(); bad_seen[l].clear(); } }
}  // namespace kb
