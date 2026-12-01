// First person (GTAIV_FIRST_PERSON, off by default): First Person Overhaul
// IV (Matias, after Thomaxius's GTA IV First-Person Mod) done again for
// 1.0.8.0 by its design, its code not taken:
//   - first person is one more step of the game's own camera button (V,
//     Back, the touchpad): on foot after far (CCamFollowPed's zoom step,
//     +360: 1 near, 2 normal, 3 far, stepped at 00A84A78 only on a press),
//     in a vehicle after the camera CarFirstPersonAfter (the bonnet camera,
//     CCamFollowVehicle +22C submode 4; the switch at 00A7B2B5); the game
//     stays on that camera underneath; the toggle key (F7) too;
//   - on foot the view is the game camera's own (the mouse and the right
//     stick look, Niko walks where you look), from the eye: the head bone
//     (1205, CPed::GetBoneMatrix 00941E30) moved forward along the level
//     view and up, further forward as you look down (over the chest); its
//     quick nods and tilts sway the view (HeadSway); in a fight the opponent
//     locked on is kept near the middle while the lock-on is held; while
//     aiming (CCamAimWeapon, type 9 under the game camera,
//     CCam::FindChildByType 009DE8E0) the view is the game camera's own and
//     the eye on its ray, so the middle of the screen is where shots go;
//     standing still and looking far away turns Niko round (TurnBodyWithView);
//   - in a vehicle the view faces the vehicle's nose, from the head's seated
//     place on the ped's root (learned per model when still: the head bone
//     lags the root by a frame or two at speed, and the lag that matches is
//     measured), with g-forces (braking leans forward, corners outward),
//     crash jolts (a spring the vehicle's velocity jumps kick, the head
//     thrown the other way), the vehicle's pitch and roll and Niko's own head
//     lean (BodyFollow); the right stick and the mouse turn the head (the
//     stick's springs back), the look-behind button shows the rear window,
//     looking right leans to the middle and left to the window; drive-bys aim
//     where the view does (CCamFollowVehicle's pitch and yaw, +190/+194 and
//     +1A8/+1AC);
//   - on a train: the seat, the train's way; getting in or out of a vehicle
//     and as a ragdoll: the head bone's own rotation;
//   - the field of view never wider than the game's level one (it widens as
//     the camera looks up, in a vehicle with speed), plus FovBoost (and
//     BaseFov on foot); nothing nearer than NearClip drawn;
//   - the head, teeth, face and hair not drawn in the camera's view
//     (SET_DRAW_PLAYER_COMPONENT's flags, 0, 7, 9, 10, while a "deferred"
//     technique group is forced, 0096AB14), but in shadows and reflections;
//     the player kept opaque (the game fades him with the camera this near);
//     with ray-traced shadows the head drawn (their scene takes it only from
//     the camera's view);
//   - the game camera, with the head, in cutscenes (unless Cutscenes: from
//     the actor, free look with the mouse, into the final camera frame
//     after CCamera::Process copies it, 009DDA67) and while a script has
//     taken the player's control (CPlayerInfo +4BC bit 20; its other bits
//     are the game's own moves);
//   - GTAIV_FIRST_PERSON_VEHICLES=0: on foot only, from the moment getting
//     out starts (no longer seated, IS_CHAR_SITTING_IN_ANY_CAR);
//   - settings in DataDir()/first_person.ini (Overhaul's names), an in-game
//     menu (Ctrl + the save key, or L3 + R3), the save key (F5) writes them,
//     and with DebugMode live tuning keys; GTAIV_FIRST_PERSON_LOG=1 logs
//     when aiming starts and ends.
// The view is written into CCamGame's frame as its update ends
// (CamGame_PostProcessHeightBasedFOV, options.cpp): rows right, forward and
// up at +10, +20, +30, the position at +40, the field of view +60, the near
// plane +64 (the final frame's layout 16 bytes in).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <strings.h>

#include "first_person_overlay.h"
#include "hook_util.h"
#include "option.h"
#include "runtime/lifted.h"
#include "runtime/runtime.h"
#include "script_natives.h"

namespace recomp::gen {

using namespace hook;

namespace {

constexpr float kPi = 3.14159265f, kDeg = 0.01745329f;

// ---- script commands --------------------------------------------------------
enum Command : uint32_t {
  GET_PLAYER_ID = 0x62E319C6,
  CONVERT_INT_TO_PLAYERINDEX = 0x5996315E,
  GET_PLAYER_CHAR = 0x511454A9,
  IS_PLAYER_PLAYING = 0x08274BA4,
  IS_CHAR_IN_ANY_CAR = 0x71184DA3,
  IS_CHAR_IN_ANY_TRAIN = 0x22434C20,
  IS_CHAR_ON_ANY_BIKE = 0x0FB44F54,
  IS_CHAR_GETTING_IN_TO_A_CAR = 0x5C8C2E39,
  IS_CHAR_SITTING_IN_ANY_CAR = 0x1DBD7385,
  IS_PED_RAGDOLL = 0x3E251ADE,
  GET_CHAR_HEADING = 0x057A3AC7,
  SET_CHAR_HEADING = 0x46B5523B,
  GET_CHAR_SPEED = 0x3E156AFC,
  IS_PED_IN_COVER = 0x5C825D83,
  SET_PED_ALPHA = 0x5AA1795C,
  GET_CAR_CHAR_IS_USING = 0x1B067237,
  GET_CAR_HEADING = 0x46803CFA,
  GET_CAR_MODEL = 0x5FF84497,
  GET_CAR_SPEED = 0x16DD2D00,
  GET_CAR_SPEED_VECTOR = 0x112E7FB1,
  GET_CURRENT_CHAR_WEAPON = 0x5AB8289F,
  GET_WEAPONTYPE_SLOT = 0x5E4F6DE3,
  IS_MOBILE_PHONE_CALL_ONGOING = 0x698F6172,
  GET_MOBILE_PHONE_TASK_SUB_TASK = 0x517B226E,
  IS_PLAYER_TARGETTING_ANYTHING = 0x665F6BB7,
  IS_PLAYER_TARGETTING_CHAR = 0x58A6457C,
  IS_PED_DOING_DRIVEBY = 0x080F3B37,
  IS_CONTROL_PRESSED = 0x0E635761,
  IS_BUTTON_PRESSED = 0x7FF21081,
  GET_POSITION_OF_ANALOGUE_STICKS = 0x4F7F4FAE,
  GET_FOLLOW_VEHICLE_CAM_SUBMODE = 0x4C7B7A29,
  SET_FOLLOW_VEHICLE_CAM_SUBMODE = 0x20BC708E,
  GET_CUTSCENE_PED_POSITION = 0x366B549F,
  GET_CHAR_MODEL = 0x0A3D60CE,
  GET_PED_MODEL_FROM_INDEX = 0x124D4571,
  SET_PLAYER_CONTROL = 0x1A6203EA,
  SET_GAME_CAMERA_CONTROLS_ACTIVE = 0x57952546,
};
enum Control : uint32_t { IN_VEH_ATTACK = 38, IN_VEH_ATTACK2 = 39, IN_VEH_LOOK_BEHIND = 50 };
enum Button : uint32_t { B_UP = 8, B_DOWN = 9, B_LEFT = 10, B_RIGHT = 11, B_CROSS = 16, B_CIRCLE = 17, B_L3 = 18, B_R3 = 19 };

// ---- the game's --------------------------------------------------------------
constexpr uint32_t kHeadBone = 1205;
constexpr uint32_t kGetBoneMatrix = 0x00941E30;    // thiscall ped: (Matrix34* out, bone tag)
constexpr uint32_t kFindChildByType = 0x009DE8E0;  // thiscall camera: (type, index)
constexpr uint32_t kPoolAt = 0x00492E00;           // thiscall pool: (handle) -> object
constexpr uint32_t kPedPool = 0x018CB03C;
constexpr uint32_t kDrawComponent = 0x012CEBB0;   // the player's components drawn (bytes, 16)
constexpr uint32_t kHeadParts[] = {0, 7, 9, 10};  // head, hair, teeth, face
constexpr uint32_t kForcedTechnique = 0x010981C8;  // the technique group drawn with (-1 none)
constexpr uint32_t kTechniqueNames = 0x018CDA08;  // the groups' names, 32 bytes each
constexpr uint32_t kTechniqueCount = 0x018CE208;
constexpr uint32_t kGetPlayerInfo = 0x007CD210;    // cdecl: player index -> CPlayerInfo
constexpr uint32_t kScriptNoControl = 0x20;        // CPlayerInfo +4BC: a script took control
constexpr uint32_t kUserPause = 0x010FCC39;        // CTimer: the pause menu's pause
constexpr uint32_t kKeyDown = 0x008A0600;          // thiscall keyboard: (DirectInput key, 1, 0)
constexpr uint32_t kKeyboard = 0x011E78C0;
constexpr uint32_t kMouseX = 0x017945D0, kMouseY = 0x017945C0;  // this frame's mouse movement
constexpr uint32_t kFinalFrame = 0x011CAEC0;       // the camera frame the game draws with
constexpr uint32_t kAimCameraType = 9, kFollowVehicleType = 2;

bool Log() {
  static const bool on = OptionOn("GTAIV_FIRST_PERSON_LOG", false);
  return on;
}
bool On() {
  static const bool on = OptionOn("GTAIV_FIRST_PERSON", false);
  return on;
}
bool InVehicles() {
  static const bool on = OptionOn("GTAIV_FIRST_PERSON_VEHICLES", true);
  return on;
}

float WrapPi(float a) {
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}
float Clamp(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
float Ease(float dt, float tau) { return dt > 0 ? 1.0f - std::exp(-dt / tau) : 0.0f; }
void Normalize(float v[3]) {
  const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (l > 1e-6f)
    for (int i = 0; i < 3; i++) v[i] /= l;
}
// Rodrigues: v turned about the unit axis k by a.
void RotAbout(float v[3], const float k[3], float a) {
  const float c = std::cos(a), s = std::sin(a);
  const float cx = k[1] * v[2] - k[2] * v[1], cy = k[2] * v[0] - k[0] * v[2], cz = k[0] * v[1] - k[1] * v[0];
  const float d = (k[0] * v[0] + k[1] * v[1] + k[2] * v[2]) * (1 - c);
  const float x = v[0] * c + cx * s + k[0] * d, y = v[1] * c + cy * s + k[1] * d, z = v[2] * c + cz * s + k[2] * d;
  v[0] = x, v[1] = y, v[2] = z;
}
// A frame (rows right, forward, up) from a yaw and a pitch.
void YawPitchFrame(float yaw, float pitch, float R[3], float F[3], float U[3]) {
  F[0] = -std::sin(yaw) * std::cos(pitch), F[1] = std::cos(yaw) * std::cos(pitch), F[2] = std::sin(pitch);
  R[0] = std::cos(yaw), R[1] = std::sin(yaw), R[2] = 0;
  U[0] = R[1] * F[2] - R[2] * F[1], U[1] = R[2] * F[0] - R[0] * F[2], U[2] = R[0] * F[1] - R[1] * F[0];
  Normalize(U);
}

double NowSeconds() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// ---- settings (DataDir()/first_person.ini) -----------------------------------
// DirectInput key codes by name (F1-F12, letters, digits), for the keys.
struct KeyName {
  const char* name;
  uint8_t code;
};
constexpr KeyName kKeys[] = {
    {"F1", 0x3B}, {"F2", 0x3C}, {"F3", 0x3D}, {"F4", 0x3E}, {"F5", 0x3F}, {"F6", 0x40}, {"F7", 0x41}, {"F8", 0x42},
    {"F9", 0x43}, {"F10", 0x44}, {"F11", 0x57}, {"F12", 0x58}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05},
    {"5", 0x06}, {"6", 0x07}, {"7", 0x08}, {"8", 0x09}, {"9", 0x0A}, {"0", 0x0B}, {"Q", 0x10}, {"W", 0x11},
    {"E", 0x12}, {"R", 0x13}, {"T", 0x14}, {"Y", 0x15}, {"U", 0x16}, {"I", 0x17}, {"O", 0x18}, {"P", 0x19},
    {"A", 0x1E}, {"S", 0x1F}, {"D", 0x20}, {"F", 0x21}, {"G", 0x22}, {"H", 0x23}, {"J", 0x24}, {"K", 0x25},
    {"L", 0x26}, {"Z", 0x2C}, {"X", 0x2D}, {"C", 0x2E}, {"V", 0x2F}, {"B", 0x30}, {"N", 0x31}, {"M", 0x32},
};
enum Dik : uint8_t {
  DIK_BACK = 0x0E, DIK_RETURN = 0x1C, DIK_LCONTROL = 0x1D, DIK_RCONTROL = 0x9D, DIK_UP = 0xC8, DIK_DOWN = 0xD0,
  DIK_LEFT = 0xCB, DIK_RIGHT = 0xCD, DIK_PRIOR = 0xC9, DIK_NEXT = 0xD1, DIK_F8 = 0x42, DIK_F9 = 0x43, DIK_F11 = 0x57,
  DIK_F12 = 0x58, DIK_J = 0x24, DIK_K = 0x25, DIK_L = 0x26,
};

const char* KeyText(int code) {
  for (const KeyName& k : kKeys)
    if (k.code == code) return k.name;
  return "none";
}
int KeyCode(const std::string& s) {
  for (const KeyName& k : kKeys)
    if (strcasecmp(k.name, s.c_str()) == 0) return k.code;
  return 0;
}

struct Settings {
  // General
  bool start_enabled = false;
  int toggle_key = 0x41, save_key = 0x3F;  // F7, F5
  bool show_messages = true, debug_mode = false, hide_head = true, cutscenes = false, invert_y = false;
  float near_clip = 0.12f, mouse_sens = 0.0016f, max_pitch_deg = 74.5f;
  // Controller
  bool camera_cycle = true, follow_foot_cam = true, car_auto_center = true, pad_invert_y = false;
  bool show_car_cam_num = false, body_turn = true;
  float foot_pitch_off_deg = 0, car_stick_speed = 3, car_look_left_deg = 130, car_look_right_deg = 150;
  float car_fp_after = 4;
  // on foot, in a vehicle, on a train
  float eye_height[3] = {0.06f, 0.09f, 0.33f}, eye_forward[3] = {0.18f, 0.12f, 0.05f}, fov_boost[3] = {0, 10, 18};
  float base_fov = 0, sway = 0.5f;
  bool sway_on = true;
  float lean_left = 0.12f, lean_right = 0.30f, body_follow = 0.7f, impact_shake = 1.0f;
  // Aim
  bool aim_align = true, aim_parallax = true;
  int aim_side = 0;  // 0 the eye, 1 the game's (the right shoulder)
  float aim_fwd_slot[16] = {-0.02f, -0.02f, -0.02f, -0.10f, -0.04f, -0.10f, -0.10f, -0.08f, -0.02f};
};
Settings S;
// Learned values kept with the settings: [Internal] (CarHeadLag, CarSeatPose,
// BikeSeatPose) and [CarSeatPoses] (model hash -> pose).
std::map<std::string, std::string> g_learned;
std::recursive_mutex g_ini_mu;

enum class T { F, B, KEY, SIDE };
struct Entry {
  const char* sec;
  const char* key;
  T type;
  void* p;
  float lo, hi;
  const char* comment;
};
#define F_(s, k, p, lo, hi, c) {s, k, T::F, &(p), lo, hi, c}
#define B_(s, k, p, c) {s, k, T::B, &(p), 0, 1, c}
const Entry kEntries[] = {
    B_("General", "StartEnabled", S.start_enabled, "1 = first person is already on when the game starts"),
    {"General", "ToggleKey", T::KEY, &S.toggle_key, 0, 0, "Key that turns first person on/off (F1-F12, a letter or digit, none)"},
    {"General", "SaveKey", T::KEY, &S.save_key, 0, 0, "Key that saves these settings; Ctrl + it (or L3 + R3) opens the in-game menu"},
    B_("General", "ShowMessages", S.show_messages, "1 = a short message when settings are saved"),
    B_("General", "DebugMode", S.debug_mode,
       "1 = live tuning keys: F11/F12 eye height, Left/Right eye forward, PgUp/PgDn FOV, J head, K/L aim, F8 state to the log"),
    B_("General", "HideHead", S.hide_head, "Hide Niko's head and hair (still in his shadow)"),
    F_("General", "NearClip", S.near_clip, 0.05f, 0.30f, "Nothing closer to the camera than this (metres) is drawn; the game's own is 0.05"),
    F_("General", "MouseSensitivity", S.mouse_sens, 0.0001f, 0.05f, "Mouse look in radians per count (vehicles, cutscenes, on foot without FollowGameCameraOnFoot)"),
    B_("General", "InvertY", S.invert_y, "1 = invert vertical mouse look"),
    F_("General", "MaxPitchDegrees", S.max_pitch_deg, 30, 89, "How far up/down you can look"),
    B_("General", "Cutscenes", S.cutscenes, "1 = cutscenes in first person too, from the actor (free look with the mouse)"),
    B_("Controller", "CameraCycle", S.camera_cycle, "1 = first person is one more step of the camera button (V / Back / touchpad)"),
    B_("Controller", "FollowGameCameraOnFoot", S.follow_foot_cam,
       "1 = on foot the view follows the game camera (stick and mouse look, walk where you look); 0 = mouse only"),
    F_("Controller", "OnFootPitchOffset", S.foot_pitch_off_deg, -30, 30, "Degrees added to the on-foot look pitch"),
    F_("Controller", "CarStickSpeed", S.car_stick_speed, 0.5f, 10, "Right stick head turn speed in vehicles (radians per second)"),
    F_("Controller", "CarLookMaxLeftDegrees", S.car_look_left_deg, 10, 170, "How far the head turns left in vehicles"),
    F_("Controller", "CarLookMaxRightDegrees", S.car_look_right_deg, 10, 170, "How far the head turns right in vehicles"),
    B_("Controller", "CarAutoCenter", S.car_auto_center, "1 = in vehicles the view returns to the front after you let go of the stick"),
    B_("Controller", "InvertY", S.pad_invert_y, "1 = invert the right stick's up/down in vehicles"),
    F_("Controller", "CarFirstPersonAfter", S.car_fp_after, 0, 5, "The game vehicle camera (0-5; 4 = bonnet) first person comes after"),
    B_("Controller", "ShowCarCameraNumber", S.show_car_cam_num, "1 = show the vehicle camera's number on each press"),
    B_("Controller", "TurnBodyWithView", S.body_turn, "1 = standing still and looking far behind turns Niko round"),
    F_("OnFoot", "EyeHeight", S.eye_height[0], -1, 1.5f, "Metres above the head"),
    F_("OnFoot", "EyeForward", S.eye_forward[0], -0.5f, 1, "Metres forward along the view"),
    F_("OnFoot", "FovBoost", S.fov_boost[0], -20, 50, "Degrees added to the field of view"),
    F_("OnFoot", "BaseFov", S.base_fov, 0, 120, "Field of view while looking level (0 = the game's)"),
    B_("OnFoot", "HeadSwayEnabled", S.sway_on, "1 = the view nods and sways with Niko's head"),
    F_("OnFoot", "HeadSway", S.sway, 0, 1, "How much"),
    F_("Car", "EyeHeight", S.eye_height[1], -1, 1.5f, nullptr),
    F_("Car", "EyeForward", S.eye_forward[1], -0.5f, 1, nullptr),
    F_("Car", "FovBoost", S.fov_boost[1], -20, 50, nullptr),
    F_("Car", "LookLeanLeft", S.lean_left, 0, 0.30f, "Metres toward the window at the full left head turn"),
    F_("Car", "LookLeanRight", S.lean_right, 0, 0.40f, "Metres toward the middle at the full right head turn"),
    F_("Car", "BodyFollow", S.body_follow, 0, 1, "How much the view tilts with the vehicle and nods with Niko's head"),
    F_("Car", "ImpactShake", S.impact_shake, 0, 2, "How hard crashes throw the head"),
    F_("Train", "EyeHeight", S.eye_height[2], -1, 1.5f, nullptr),
    F_("Train", "EyeForward", S.eye_forward[2], -0.5f, 1, nullptr),
    F_("Train", "FovBoost", S.fov_boost[2], -20, 50, nullptr),
    B_("Aim", "AlignToAimCamera", S.aim_align, "1 = while aiming the view is the aim camera's (shots go to the crosshair)"),
    B_("Aim", "EyeOnAimRay", S.aim_parallax, "1 = and the eye slides onto its ray"),
    {"Aim", "AimSide", T::SIDE, &S.aim_side, 0, 0, "Where the aim ray starts: center (the eye), game (the right shoulder: the eye moves onto it)"},
};
#undef F_
#undef B_

std::string IniPath() { return DataDir() + "/first_person.ini"; }

std::string Trim(const std::string& s) {
  const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void Apply(const Entry& e, const std::string& v) {
  switch (e.type) {
    case T::F: {
      char* end = nullptr;
      const float f = std::strtof(v.c_str(), &end);
      if (end != v.c_str() && std::isfinite(f)) *static_cast<float*>(e.p) = Clamp(f, e.lo, e.hi);
      break;
    }
    case T::B:
      if (v == "1" || strcasecmp(v.c_str(), "true") == 0 || strcasecmp(v.c_str(), "on") == 0) *static_cast<bool*>(e.p) = true;
      if (v == "0" || strcasecmp(v.c_str(), "false") == 0 || strcasecmp(v.c_str(), "off") == 0) *static_cast<bool*>(e.p) = false;
      break;
    case T::KEY:
      *static_cast<int*>(e.p) = KeyCode(v);
      break;
    case T::SIDE:
      *static_cast<int*>(e.p) = strcasecmp(v.c_str(), "game") == 0 ? 1 : 0;
      break;
  }
}

std::string Format(const Entry& e) {
  char b[32];
  switch (e.type) {
    case T::F: std::snprintf(b, sizeof b, "%.4g", double(*static_cast<float*>(e.p))); return b;
    case T::B: return *static_cast<bool*>(e.p) ? "1" : "0";
    case T::KEY: return KeyText(*static_cast<int*>(e.p));
    case T::SIDE: {
      const int side = *static_cast<int*>(e.p);
      return side == 1 ? "game" : "center";
    }
  }
  return "";
}

bool LoadIni() {
  std::lock_guard<std::recursive_mutex> lock(g_ini_mu);
  std::ifstream in(IniPath());
  if (!in) return false;
  std::string line, sec;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (line.empty() || line[0] == ';') continue;
    if (line[0] == '[') {
      sec = Trim(line.substr(1, line.find(']') - 1));
      continue;
    }
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = Trim(line.substr(0, eq)), val = Trim(line.substr(eq + 1));
    for (const Entry& e : kEntries)
      if (strcasecmp(e.sec, sec.c_str()) == 0 && strcasecmp(e.key, key.c_str()) == 0) Apply(e, val);
    int slot = -1;
    if (std::sscanf(key.c_str(), "Slot%d", &slot) == 1 && slot >= 0 && slot < 16) {
      const float f = std::strtof(val.c_str(), nullptr);
      if (strcasecmp(sec.c_str(), "AimEyeForward") == 0) S.aim_fwd_slot[slot] = Clamp(f, -0.4f, 0.6f);
    }
    if (strcasecmp(sec.c_str(), "Internal") == 0 || strcasecmp(sec.c_str(), "CarSeatPoses") == 0) g_learned[sec + "/" + key] = val;
  }
  return true;
}

bool SaveIni() {
  std::lock_guard<std::recursive_mutex> lock(g_ini_mu);
  std::ostringstream o;
  o << "; First person (Liberty Pro Max, after First Person Overhaul IV). Delete a line for its default.\n";
  const char* sec = "";
  for (const Entry& e : kEntries) {
    if (std::strcmp(sec, e.sec) != 0) o << "\n[" << (sec = e.sec) << "]\n";
    if (e.comment) o << "; " << e.comment << "\n";
    o << e.key << " = " << Format(e) << "\n";
  }
  o << "\n[AimEyeForward]\n; Extra eye offset while aiming (metres, + forward), per weapon slot (5 = assault rifles)\n";
  for (int i = 0; i < 16; i++) o << "Slot" << i << " = " << S.aim_fwd_slot[i] << "\n";
  for (const char* learned : {"Internal", "CarSeatPoses"}) {
    o << "\n[" << learned << "]\n";
    if (std::strcmp(learned, "Internal") == 0) o << "; Learned in vehicles: the head's lag and seated place\n";
    const std::string prefix = std::string(learned) + "/";
    for (const auto& [k, v] : g_learned)
      if (k.rfind(prefix, 0) == 0) o << k.substr(prefix.size()) << " = " << v << "\n";
  }
  MakeDirs(DataDir());
  const std::string path = IniPath(), tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) return false;
    out << o.str();
    if (!out) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

std::string Learned(const std::string& k) {
  std::lock_guard<std::recursive_mutex> lock(g_ini_mu);
  const auto it = g_learned.find(k);
  return it == g_learned.end() ? "" : it->second;
}
void Learn(std::initializer_list<std::pair<std::string, std::string>> values) {
  std::lock_guard<std::recursive_mutex> lock(g_ini_mu);
  for (const auto& [k, v] : values) g_learned[k] = v;
  SaveIni();
}

// ---- state ------------------------------------------------------------------
// The camera button's step (both cameras share it), and the toggle key.
bool g_first_person = false;

// What the main loop found this frame (GtaivFirstPersonFrame), for the camera
// (both on the game's main thread).
struct Sim {
  uint32_t frame = 0;      // +1 each main loop
  uint32_t ped_ptr = 0;    // the player's CPed while the view is Niko's, else 0
  uint32_t me = 0;         // the player's CPed
  bool in_car = false, in_train = false, on_bike = false, transition = false, ragdoll = false;
  bool exiting = false;  // getting out of a vehicle (first person again from its start, on foot only too)
  bool cutscene = false;   // a cutscene in first person (Cutscenes)
  bool paused = false;
  float veh_heading = 0;   // degrees
  bool veh_heading_ok = false;
  uint32_t car_model = 0;
  float acc_f = 0, acc_s = 0;  // g-forces from the vehicle's speed and turn rate
  bool acc_ok = false;
  float imp[3] = {0, 0, 0};    // running sum of the vehicle's velocity jumps (forward, right, up)
  float char_heading = 0;      // degrees
  int weapon = 0, weapon_slot = -1;
  bool phone_out = false, phone_call = false, driveby = false, look_behind = false;
  float pad_rx = 0, pad_ry = 0;
  float mouse_x = 0, mouse_y = 0;  // this frame's mouse movement, for the view
  uint32_t melee_target = 0;       // CPed
  float cs_pos[3] = {0, 0, 0};
  bool cs_pos_ok = false;
} g;

// What the camera made of it, for the main loop.
struct View {
  float yaw = 0, pitch = 0;
  bool ok = false, aiming = false;
} g_view;

// The mouse's look on top of the view (vehicles, cutscenes, on foot without
// FollowGameCameraOnFoot), taken once a frame.
struct Look {
  float yaw = 0, pitch = 0;
  uint32_t frame = 0;
  void Take(bool upright) {
    if (frame == g.frame) return;
    frame = g.frame;
    if (g.paused || !upright) return;
    float mx = g.mouse_x, my = g.mouse_y;
    if (std::fabs(mx) < 1.5f) mx = 0;  // sub-pixel jitter
    if (std::fabs(my) < 1.5f) my = 0;
    yaw -= Clamp(mx, -200, 200) * S.mouse_sens;
    pitch -= Clamp(my, -200, 200) * S.mouse_sens * (S.invert_y ? -1 : 1);
    pitch = Clamp(pitch, -S.max_pitch_deg * kDeg, S.max_pitch_deg * kDeg);
  }
  void Reset() { yaw = pitch = 0; }
} g_look;

std::atomic<bool> g_head_hidden{false};  // read where the game draws (0096AB14)
bool g_menu_open = false;

// What the overlay shows (first_person_overlay.mm, on the render thread).
std::mutex g_overlay_mu;
FirstPersonOverlay g_overlay;
double g_message_until = 0;

void Toast(const std::string& s) {
  if (!S.show_messages) return;
  std::lock_guard<std::mutex> lock(g_overlay_mu);
  g_overlay.message = s;
  g_message_until = NowSeconds() + 3.5;
}

void SetFirstPerson(bool on) {
  if (on != g_first_person) g_look.Reset();
  g_first_person = on;
}

// ---- guest calls -------------------------------------------------------------
gaddr Handler(Ctx& c, Command command) {
  static std::map<uint32_t, gaddr> known;
  const auto it = known.find(command);
  if (it != known.end()) return it->second;
  const gaddr handler = natives::Find(c, command);
  known[command] = handler;
  return handler;
}

// Commands from the main loop: a call frame below the stack, the registers
// and the stack pointer given back when it ends.
struct Calls {
  Ctx& c;
  KeepRegs keep;
  uint32_t esp, base;
  explicit Calls(Ctx& ctx) : c(ctx), keep(ctx), esp(ctx.esp) {
    c.esp = (esp - natives::kSize - 0x100) & ~0xFu;
    base = c.esp;
  }
  ~Calls() { c.esp = esp; }
  uint32_t Out() const { return base + natives::kOut; }
  uint32_t Run(Command command, std::initializer_list<uint32_t> args) {
    const gaddr handler = Handler(c, command);
    return handler ? natives::Call(c, base, handler, args) : 0;
  }
  bool Flag(Command command, std::initializer_list<uint32_t> args) { return (Run(command, args) & 0xFF) != 0; }
  uint32_t Get(Command command, std::initializer_list<uint32_t> args) {
    Wr32(Out(), 0);
    Run(command, args);
    return Rd32(Out());
  }
  float GetF(Command command, std::initializer_list<uint32_t> args) {
    Wr32(Out(), 0);
    Run(command, args);
    return RdF32(Out());
  }
  // A vector result (the out pointer at Out()): the first temporary (+20)
  // once the command noted it (+0C), else where it wrote.
  bool Vec(float out[3]) const {
    const uint32_t ctx = base + natives::kCtx;
    const uint32_t src = Rd32(ctx + 0x0C) ? ctx + 0x20 : Out();
    for (int i = 0; i < 3; i++) out[i] = RdF32(src + 4 * i);
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
  }
  void ClearOut() {
    for (uint32_t i = 0; i < 16; i += 4) Wr32(Out() + i, 0);
  }
};

bool KeyDown(Ctx& c, int code) {
  if (!code) return false;
  KeepRegs keep(c);
  c.ecx = kKeyboard;
  return (CallGuest(c, kKeyDown, {uint32_t(code), 1, 0}) & 0xFF) != 0;
}

// A bone's world matrix (rows x, y, z at 0, 4, 8: for the head y looks and
// z is the left; the position at 12).
bool BoneMatrix(Ctx& c, uint32_t ped, float m[16]) {
  if (!ped) return false;
  KeepRegs keep(c);
  const uint32_t esp = c.esp;
  c.esp = (esp - 0x80) & ~0xFu;
  const uint32_t out = c.esp;
  std::memset(GPtr(out), 0, 64);
  c.ecx = ped;
  CallGuest(c, kGetBoneMatrix, {out, kHeadBone});
  for (int i = 0; i < 16; i++) m[i] = RdF32(out + 4 * i);
  c.esp = esp;
  return std::isfinite(m[12]) && std::isfinite(m[4]) && (m[12] != 0 || m[13] != 0 || m[14] != 0);
}

// An entity's world matrix (right, forward, up at 0, 4, 8; the position at 12).
bool EntityMatrix(uint32_t ent, float m[16]) {
  const uint32_t p = ent ? Rd32(ent + 0x20) : 0;
  if (!p) return false;
  for (int i = 0; i < 16; i++) m[i] = RdF32(p + 4 * i);
  return std::isfinite(m[12]) && std::isfinite(m[4]);
}

// A live camera of this type under `cam`, or 0 (one fading out after its
// turn, as the aim camera when the aim button is let go, is not).
uint32_t ChildCamera(Ctx& c, uint32_t cam, uint32_t type) {
  if (!cam) return 0;
  KeepRegs keep(c);
  c.ecx = cam;
  const uint32_t child = uint32_t(CallGuest(c, kFindChildByType, {type, 0}));
  return child && (Rd8(child + 0x13C) & 4) ? child : 0;  // +13C bit 2: live
}

// ---- the main loop: what the view needs, from the scripts' commands ---------

// The opponent in a fight: the ped locked on while the lock-on is held
// (peds' script handles: their pool index << 8 | its flags byte).
void Melee(Calls& k, uint32_t player, uint32_t ped) {
  g.melee_target = 0;
  const uint32_t me = g.me, pool = Rd32(kPedPool);
  float mm[16];
  if (!ped || g.weapon_slot > 1 || g.in_car || g.in_train || !pool || !EntityMatrix(me, mm) ||
      !k.Flag(IS_PLAYER_TARGETTING_ANYTHING, {player}))
    return;
  const uint32_t storage = Rd32(pool), flags = Rd32(pool + 4);
  const int32_t size = int32_t(Rd32(pool + 8)), stride = int32_t(Rd32(pool + 12));
  if (!storage || !flags || size <= 0 || size > 4096 || stride < 0x200) return;
  for (int32_t i = 0; i < size; i++) {
    const uint8_t f = Rd8(flags + uint32_t(i));
    if (f & 0x80) continue;
    const uint32_t pe = storage + uint32_t(i * stride);
    float pm[16];
    if (pe == me || !EntityMatrix(pe, pm)) continue;
    const float dx = pm[12] - mm[12], dy = pm[13] - mm[13], dz = pm[14] - mm[14];
    if (dx * dx + dy * dy + dz * dz > 100) continue;
    if (k.Flag(IS_PLAYER_TARGETTING_CHAR, {player, (uint32_t(i) << 8) | f})) {
      g.melee_target = pe;
      return;
    }
  }
}

// The vehicle: its heading and model, g-forces from its speed and turn rate,
// and the jumps of its velocity (crashes, being hit) in its own axes.
void Vehicle(Calls& k, uint32_t ped, double now) {
  static float last_speed = 0, last_heading = 0, acc_f = 0, acc_s = 0;
  static double last_t = 0;
  static bool have = false;
  static uint32_t jolt_car = 0;
  static float jolt_v[3];
  static double jolt_t = 0;
  static bool jolt_ok = false;
  static int world = 0, local = 0;
  bool ok = false;
  if (g.in_car && !g.in_train && ped) {
    const uint32_t car = k.Get(GET_CAR_CHAR_IS_USING, {ped, k.Out()});
    if (car) {
      g.car_model = k.Get(GET_CAR_MODEL, {car, k.Out()});
      const float h = k.GetF(GET_CAR_HEADING, {car, k.Out()});
      if (h > -400 && h < 400) g.veh_heading = h, ok = true;
      const float sp = k.GetF(GET_CAR_SPEED, {car, k.Out()});
      const float dt = have ? float(now - last_t) : 0;
      if (ok && have && dt > 0.005f && dt < 0.2f) {
        float dh = h - last_heading;
        while (dh > 180) dh -= 360;
        while (dh < -180) dh += 360;
        const float af = (sp - last_speed) / dt, as = -sp * (dh * kDeg) / dt;
        const float e = Ease(dt, 0.12f);
        acc_f += (af - acc_f) * e, acc_s += (as - acc_s) * e;
        g.acc_f = acc_f, g.acc_s = acc_s, g.acc_ok = true;
      }
      if (dt > 0 || !have) last_speed = sp, last_heading = h, last_t = now, have = ok;
      float v[3] = {0, 0, 0};
      k.ClearOut();
      k.Run(GET_CAR_SPEED_VECTOR, {car, k.Out(), 0});
      const bool got = ok && k.Vec(v) && std::fabs(v[0]) < 250 && std::fabs(v[1]) < 250 && std::fabs(v[2]) < 250;
      const float hr = h * kDeg, fx = -std::sin(hr), fy = std::cos(hr), rx = std::cos(hr), ry = std::sin(hr);
      if (got && sp > 8) {  // which frame the vector is in: the world's, or the vehicle's (+y forward)
        const float n = std::sqrt(v[0] * v[0] + v[1] * v[1]) + 1e-3f;
        const float aw = (v[0] * fx + v[1] * fy) / n, al = v[1] / n;
        if (aw > 0.9f && al < 0.7f && world < 1000) world++;
        else if (al > 0.9f && aw < 0.7f && local < 1000) local++;
      }
      const bool own = local > world;
      const float jdt = jolt_t > 0 ? float(now - jolt_t) : 0;
      if (got && jolt_ok && car == jolt_car && jdt > 0 && jdt < 0.1f) {
        const float dx = v[0] - jolt_v[0], dy = v[1] - jolt_v[1], dz = v[2] - jolt_v[2];
        const float df = own ? dy : dx * fx + dy * fy, ds = own ? dx : dx * rx + dy * ry;
        const float mag = std::sqrt(df * df + ds * ds + dz * dz);
        const float allow = 0.8f + 14 * jdt;  // what hard braking, cornering or a fall does in a frame
        if (mag > allow) {
          const float s = (mag - allow) / mag;
          g.imp[0] += df * s, g.imp[1] += ds * s, g.imp[2] += dz * s;
        }
      }
      if (got) std::memcpy(jolt_v, v, sizeof v), jolt_car = car, jolt_t = now, jolt_ok = true;
      else jolt_ok = false;
    }
  }
  if (!ok) g.acc_ok = false;
  if (!g.in_car || g.in_train) g.car_model = 0;
  g.veh_heading_ok = ok;
}

// Standing still and looking far from where Niko faces turns him round.
void BodyTurn(Calls& k, uint32_t ped, bool control, float dt) {
  static bool turning = false;
  bool can = S.body_turn && g.ped_ptr && !g.cutscene && !g.in_car && !g.in_train && !g.transition && !g.ragdoll &&
             !g_view.aiming && g_view.ok && control && dt > 0 && dt < 0.1f && !g_menu_open;
  if (can && k.GetF(GET_CHAR_SPEED, {ped, k.Out()}) > 0.5f) can = false;
  if (can && k.Flag(IS_PED_IN_COVER, {ped})) can = false;
  if (!can) {
    turning = false;
    return;
  }
  const float h = g.char_heading * kDeg, diff = WrapPi(g_view.yaw - h);
  if (std::fabs(diff) > 95 * kDeg) turning = true;
  if (!turning) return;
  const float step = std::min(220 * kDeg * dt, std::fabs(diff));
  k.Run(SET_CHAR_HEADING, {ped, Bits((h + (diff > 0 ? step : -step)) / kDeg)});
  if (std::fabs(diff) < 15 * kDeg) turning = false;
}

// Cutscenes in first person: the actor who is Niko (by model, the one that
// moves), else the first one that appears.
void CutsceneActor(Calls& k, uint32_t ped) {
  constexpr int kSlots = 12;
  static uint32_t niko_model = 0;
  static float last[kSlots][3];
  static double moved[kSlots] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  static int index = -1;
  if (!g.cutscene) {
    index = -1, g.cs_pos_ok = false;
    for (double& m : moved) m = -1;
    return;
  }
  if (!niko_model && ped) niko_model = k.Get(GET_CHAR_MODEL, {ped, k.Out()});
  const double now = NowSeconds();
  float pos[kSlots][3];
  bool ok[kSlots];
  int match = -1, moving = -1;
  for (int i = 0; i < kSlots; i++) {
    k.ClearOut();
    k.Run(GET_CUTSCENE_PED_POSITION, {uint32_t(i), k.Out()});
    ok[i] = k.Vec(pos[i]) && (pos[i][0] != 0 || pos[i][1] != 0 || pos[i][2] != 0);
    if (!ok[i] || !niko_model || k.Get(GET_PED_MODEL_FROM_INDEX, {uint32_t(i), k.Out()}) != niko_model) continue;
    if (match < 0) match = i;
    const float dx = pos[i][0] - last[i][0], dy = pos[i][1] - last[i][1], dz = pos[i][2] - last[i][2];
    if (moved[i] < 0 || dx * dx + dy * dy + dz * dz > 1e-4f) moved[i] = now;
    std::memcpy(last[i], pos[i], sizeof last[i]);
    if (now - moved[i] < 2 && moving < 0) moving = i;
  }
  const int pick = moving >= 0 ? moving : match;
  if (pick >= 0) index = pick;
  else if (index < 0 || !ok[index])
    for (int i = 0; i < kSlots && (index < 0 || !ok[index]); i++)
      if (ok[i]) index = i;
  g.cs_pos_ok = index >= 0 && ok[index];
  if (g.cs_pos_ok) std::memcpy(g.cs_pos, pos[index], sizeof g.cs_pos);
}

// ---- the in-game settings menu -----------------------------------------------
enum class H { BOOL, PCT, NUM, MOUSE, FOV, CM, RELOAD, CLOSE };
struct Item {
  const char* label;
  H type;
  float* f;
  bool* b;
  float lo, hi, step;
};
const Item kMenu[] = {
    {"Head sway on foot", H::BOOL, nullptr, &S.sway_on, 0, 1, 1},
    {"    How much", H::PCT, &S.sway, nullptr, 0, 1, 0.05f},
    {"View follows the vehicle and body", H::PCT, &S.body_follow, nullptr, 0, 1, 0.05f},
    {"Head jolt in crashes", H::PCT, &S.impact_shake, nullptr, 0, 2, 0.10f},
    {"Stick speed in vehicles", H::NUM, &S.car_stick_speed, nullptr, 0.5f, 10, 0.25f},
    {"Mouse sensitivity", H::MOUSE, &S.mouse_sens, nullptr, 0.0001f, 0.05f, 0},
    {"View returns to the front (vehicle)", H::BOOL, nullptr, &S.car_auto_center, 0, 1, 1},
    {"Niko turns when you look behind", H::BOOL, nullptr, &S.body_turn, 0, 1, 1},
    {"Lean out looking left", H::CM, &S.lean_left, nullptr, 0, 0.30f, 0.02f},
    {"Lean in looking right", H::CM, &S.lean_right, nullptr, 0, 0.40f, 0.02f},
    {"Eye forward on foot", H::CM, &S.eye_forward[0], nullptr, -0.10f, 0.40f, 0.01f},
    {"Eye forward in vehicles", H::CM, &S.eye_forward[1], nullptr, -0.10f, 0.40f, 0.01f},
    {"Hide the body near the camera", H::CM, &S.near_clip, nullptr, 0.05f, 0.30f, 0.01f},
    {"Field of view on foot", H::FOV, &S.fov_boost[0], nullptr, -20, 50, 1},
    {"Field of view in vehicles", H::FOV, &S.fov_boost[1], nullptr, -20, 50, 1},
    {"Cutscenes in first person", H::BOOL, nullptr, &S.cutscenes, 0, 1, 1},
    {"Reload the settings (undo changes)", H::RELOAD, nullptr, nullptr, 0, 0, 0},
    {"Save and close", H::CLOSE, nullptr, nullptr, 0, 0, 0},
};

std::string MenuValue(const Item& it) {
  char b[48];
  switch (it.type) {
    case H::BOOL: return *it.b ? "ON" : "OFF";
    case H::PCT: std::snprintf(b, sizeof b, "%d %%", int(std::floor(*it.f * 100 + 0.5f))); return b;
    case H::NUM: std::snprintf(b, sizeof b, "%.2f", double(*it.f)); return b;
    case H::MOUSE: std::snprintf(b, sizeof b, "x %.2f", double(*it.f / 0.0016f)); return b;
    case H::FOV: std::snprintf(b, sizeof b, "%+d", int(std::floor(*it.f + 0.5f))); return b;
    case H::CM: std::snprintf(b, sizeof b, "%d cm", int(std::floor(*it.f * 100 + 0.5f))); return b;
    default: return "";
  }
}

void MenuChange(const Item& it, int dir) {
  switch (it.type) {
    case H::BOOL: *it.b = dir == 0 ? !*it.b : dir > 0; break;
    case H::MOUSE: *it.f = Clamp(*it.f * (dir > 0 ? 1.1f : 1 / 1.1f), it.lo, it.hi); break;
    case H::PCT:
    case H::NUM:
    case H::FOV:
    case H::CM: {
      const float v = std::floor((*it.f + it.step * float(dir)) / it.step + 0.5f) * it.step;
      *it.f = Clamp(v, it.lo, it.hi);
      break;
    }
    default: break;
  }
}

void Menu(Calls& k, uint32_t player, bool toggle, bool had_control) {
  static int sel = 0;
  static uint32_t prev = 0;
  static double repeat_at = 0;
  static bool l3r3_was = false, hand_back = true;
  const bool l3r3 = k.Flag(IS_BUTTON_PRESSED, {0, B_L3}) && k.Flag(IS_BUTTON_PRESSED, {0, B_R3});
  if (l3r3 && !l3r3_was) toggle = true;
  l3r3_was = l3r3;
  auto close = [&] {
    g_menu_open = false;
    {
      std::lock_guard<std::mutex> lock(g_overlay_mu);
      g_overlay.menu = false;
    }
    k.Run(SET_GAME_CAMERA_CONTROLS_ACTIVE, {1});
    if (hand_back) k.Run(SET_PLAYER_CONTROL, {player, 1});
    Toast(SaveIni() ? "First person: settings saved" : "First person: could not save the settings");
  };
  if (toggle) {
    if (g_menu_open) return close();
    g_menu_open = true, prev = ~0u, hand_back = had_control;
  }
  if (!g_menu_open) return;
  k.Run(SET_PLAYER_CONTROL, {player, 0});
  k.Run(SET_GAME_CAMERA_CONTROLS_ACTIVE, {0});

  const int n = int(std::size(kMenu));
  sel = std::clamp(sel, 0, n - 1);
  uint32_t cur = 0;
  auto pressed = [&](int key, uint32_t button) { return KeyDown(k.c, key) || k.Flag(IS_BUTTON_PRESSED, {0, button}); };
  if (pressed(DIK_UP, B_UP)) cur |= 1;
  if (pressed(DIK_DOWN, B_DOWN)) cur |= 2;
  if (pressed(DIK_LEFT, B_LEFT)) cur |= 4;
  if (pressed(DIK_RIGHT, B_RIGHT)) cur |= 8;
  if (pressed(DIK_RETURN, B_CROSS)) cur |= 16;
  if (pressed(DIK_BACK, B_CIRCLE)) cur |= 32;
  const double now = NowSeconds();
  uint32_t hit = 0;
  if (prev == ~0u) {
    repeat_at = now + 0.4;  // what is held from the opening press does not count
  } else {
    hit = cur & ~prev;
    if (hit) repeat_at = now + 0.4;
    else if ((cur & 15) && now >= repeat_at) hit = cur & 15, repeat_at = now + 0.07;
  }
  prev = cur;
  if (hit & 1) sel = (sel + n - 1) % n;
  if (hit & 2) sel = (sel + 1) % n;
  const Item& it = kMenu[sel];
  if (hit & 4) MenuChange(it, -1);
  if (hit & 8) MenuChange(it, +1);
  if (hit & 16) {
    if (it.type == H::BOOL) MenuChange(it, 0);
    else if (it.type == H::RELOAD) Toast(LoadIni() ? "First person: settings reloaded" : "First person: no settings file");
    else if (it.type == H::CLOSE) return close();
  }
  if (hit & 32) return close();

  std::lock_guard<std::mutex> lock(g_overlay_mu);
  g_overlay.menu = true, g_overlay.selected = sel;
  g_overlay.title = "First person - settings";
  g_overlay.rows.clear();
  for (const Item& item : kMenu) g_overlay.rows.emplace_back(item.label, MenuValue(item));
  g_overlay.footer = {"On foot with a pad: the game's own sensitivity (Settings > Controls)",
                      "Arrows or d-pad: choose and change    Enter or A/Cross: accept",
                      "Ctrl + save key, L3 + R3, Backspace or B/Circle: save and close"};
}

// The debug mode's live tuning keys (on their press).
void DebugKeys(Calls& k) {
  static uint32_t prev = 0;
  const int ctx = g.in_train ? 2 : g.in_car ? 1 : 0;
  const uint8_t keys[] = {DIK_F11, DIK_F12, DIK_LEFT, DIK_RIGHT, DIK_PRIOR, DIK_NEXT, DIK_F9, DIK_F8, DIK_J, DIK_K, DIK_L};
  uint32_t cur = 0;
  for (size_t i = 0; i < std::size(keys); i++)
    if (KeyDown(k.c, keys[i])) cur |= 1u << i;
  const uint32_t hit = cur & ~prev;
  prev = cur;
  if (!hit || g_menu_open) return;
  char b[96] = "";
  if (hit & 1) S.eye_height[ctx] -= 0.01f, std::snprintf(b, sizeof b, "eye height %.2f", double(S.eye_height[ctx]));
  if (hit & 2) S.eye_height[ctx] += 0.01f, std::snprintf(b, sizeof b, "eye height %.2f", double(S.eye_height[ctx]));
  if (hit & 4) S.eye_forward[ctx] -= 0.01f, std::snprintf(b, sizeof b, "eye forward %.2f", double(S.eye_forward[ctx]));
  if (hit & 8) S.eye_forward[ctx] += 0.01f, std::snprintf(b, sizeof b, "eye forward %.2f", double(S.eye_forward[ctx]));
  if (hit & 16) S.fov_boost[ctx] += 1, std::snprintf(b, sizeof b, "fov boost %+.0f", double(S.fov_boost[ctx]));
  if (hit & 32) S.fov_boost[ctx] -= 1, std::snprintf(b, sizeof b, "fov boost %+.0f", double(S.fov_boost[ctx]));
  if (hit & 64) g_look.Reset(), std::snprintf(b, sizeof b, "view recentred");
  if (hit & 128)
    std::fprintf(stderr,
                 "first person: on %d view %d car %d train %d bike %d transition %d ragdoll %d aiming %d weapon %d slot %d "
                 "heading %.1f vehicle %.1f g %.2f %.2f melee %08x yaw %.2f pitch %.2f look %.2f %.2f\n",
                 g_first_person, g.ped_ptr != 0, g.in_car, g.in_train, g.on_bike, g.transition, g.ragdoll, g_view.aiming,
                 g.weapon, g.weapon_slot, double(g.char_heading), double(g.veh_heading), double(g.acc_f), double(g.acc_s),
                 g.melee_target, double(g_view.yaw), double(g_view.pitch), double(g_look.yaw), double(g_look.pitch));
  if (hit & 256) S.hide_head = !S.hide_head, std::snprintf(b, sizeof b, "hide head %d", S.hide_head);
  if (hit & 512) S.aim_align = !S.aim_align, std::snprintf(b, sizeof b, "align to aim camera %d", S.aim_align);
  if (hit & 1024) S.aim_parallax = !S.aim_parallax, std::snprintf(b, sizeof b, "eye on aim ray %d", S.aim_parallax);
  if (*b) Toast(std::string("First person: ") + b);
}

}  // namespace

bool GtaivFirstPerson() { return On() && g_first_person; }


// CCamFollowPed's zoom step (add dword [esi+360], 1), made only when the
// camera button is pressed: from far, first person (far kept underneath);
// in first person, out of it and on to near (4, which the game wraps).
void hook_00A84A78(Ctx& c) {
  const uint32_t step = c.esi + 0x360;
  if (On() && S.camera_cycle) {
    if (g_first_person) {
      SetFirstPerson(false);
    } else if (Rd32(step) == 3) {
      SetFirstPerson(true);
      return;
    }
  }
  Wr32(step, Rd32(step) + 1);
}

// CCamFollowVehicle's next submode (movsx eax, byte [esi+22C]; a switch on
// it follows, above 5 none): leaving CarFirstPersonAfter, first person (that
// camera kept); in first person, out of it and on.
void hook_00A7B2B5(Ctx& c) {
  int32_t mode = int8_t(Rd8(c.esi + 0x22C));
  const int after = int(S.car_fp_after + 0.5f);
  if (On() && InVehicles() && S.camera_cycle) {
    if (g_first_person) SetFirstPerson(false);
    else if (mode == after) SetFirstPerson(true), mode = 6;
  }
  if (On() && S.show_car_cam_num) {
    char b[64];
    if (mode == 6) std::snprintf(b, sizeof b, "Vehicle camera: first person (game %d)", after);
    else std::snprintf(b, sizeof b, "Vehicle camera: %d", (mode + 1) % 6);
    Toast(b);
  }
  c.eax = uint32_t(mode);
}

namespace {
// Whether a technique group is one the camera's own view is drawn with
// ("deferred", "deferredalphaclip"...): by name, the table read once full.
bool CameraTechnique(int32_t group) {
  static uint64_t camera = 0;
  static int32_t known = 0;
  const int32_t count = std::min<int32_t>(int32_t(Rd32(kTechniqueCount)), 64);
  for (; known < count; known++)
    if (std::strncmp(reinterpret_cast<const char*>(GPtr(kTechniqueNames + 32 * uint32_t(known))), "deferred", 8) == 0)
      camera |= 1ull << known;
  return group >= 0 && group < 64 && (camera >> group & 1);
}
}  // namespace

// The player's component edi drawn or not (cmp byte [edi+012CEBB0], 0; je
// past it): the head first person hides kept out of the camera's own view
// only (the deferred groups), so it is in shadow maps ("wd", the sun's
// cascades with none forced) and reflections all the same.
void hook_0096AB14(Ctx& c) {
  uint8_t draw = Rd8(kDrawComponent + c.edi);
  if (!draw && g_head_hidden && std::find(std::begin(kHeadParts), std::end(kHeadParts), c.edi) != std::end(kHeadParts) &&
      !CameraTechnique(int32_t(Rd32(kForcedTechnique))))
    draw = 1;
  CmpFlags<1>(c, draw, 0);
}

// Once a frame, from the main loop (where the scripts' commands are safe).
void GtaivFirstPersonFrame(Ctx& c) {
  if (!On()) return;
  static bool started = false;
  if (!started) {
    started = true;
    if (!LoadIni()) SaveIni();  // the defaults, to edit
    if (const char* e = std::getenv("GTAIV_FIRST_PERSON_START"); e && *e) S.start_enabled = *e == '1';
    g_first_person = S.start_enabled;
  }
  g.frame++;
  static double last = 0;
  const double now = NowSeconds();
  const float dt = last > 0 ? float(std::min(now - last, 0.25)) : 0;
  last = now;
  g.paused = Rd8(kUserPause) != 0;
  g.mouse_x = float(int32_t(Rd32(kMouseX))), g.mouse_y = float(int32_t(Rd32(kMouseY)));
  g.ped_ptr = 0, g.cutscene = false;

  Calls k(c);
  g.me = uint32_t(CallGuest(c, natives::kFindPlayerPed, {}));
  if (!g.me) return;
  const bool cutscene = uint8_t(CallGuest(c, natives::kCutsceneRunning, {}));
  const uint32_t player = k.Run(CONVERT_INT_TO_PLAYERINDEX, {k.Run(GET_PLAYER_ID, {})});
  const uint32_t ped = k.Get(GET_PLAYER_CHAR, {player, k.Out()});
  if (!ped || !k.Flag(IS_PLAYER_PLAYING, {player})) return;
  const uint32_t info = uint32_t(CallGuest(c, kGetPlayerInfo, {player}));
  const uint32_t no_control = info ? Rd32(info + 0x4BC) : 0;
  const bool scripted = (no_control & kScriptNoControl) && !g_menu_open;

  // The keys: the toggle key, the save key (Ctrl + it: the menu), the debug ones.
  {
    static bool toggle_was = false, save_was = false;
    const bool ctrl = KeyDown(c, DIK_LCONTROL) || KeyDown(c, DIK_RCONTROL);
    const bool toggle = KeyDown(c, S.toggle_key) && !ctrl, save = KeyDown(c, S.save_key);
    if (toggle && !toggle_was && !g_menu_open && !g.paused) SetFirstPerson(!g_first_person);
    bool menu = false;
    if (save && !save_was && !g.paused) {
      if (ctrl) menu = true;
      else Toast(SaveIni() ? "First person: settings saved" : "First person: could not save the settings");
    }
    toggle_was = toggle, save_was = save;
    if (!g.paused) Menu(k, player, menu, no_control == 0);
    if (S.debug_mode && !g.paused) DebugKeys(k);
  }

  g.in_car = k.Flag(IS_CHAR_IN_ANY_CAR, {ped});
  g.in_train = k.Flag(IS_CHAR_IN_ANY_TRAIN, {ped});
  g.on_bike = g.in_car && k.Flag(IS_CHAR_ON_ANY_BIKE, {ped});
  const bool getting_in = k.Flag(IS_CHAR_GETTING_IN_TO_A_CAR, {ped});
  const bool sitting = !g.in_car || g.in_train || k.Flag(IS_CHAR_SITTING_IN_ANY_CAR, {ped});
  g.transition = getting_in || !sitting;
  // Getting out: no longer seated after having been, still in the vehicle.
  static bool seated = false;
  if (!g.in_car) seated = false;
  else if (sitting && !getting_in) seated = true;
  g.exiting = g.in_car && seated && !sitting;
  {
    const bool ragdoll = k.Flag(IS_PED_RAGDOLL, {ped});
    if (ragdoll != g.ragdoll) g_look.Reset();  // no stale mouse look on the tumble
    g.ragdoll = ragdoll;
  }
  {
    const float h = k.GetF(GET_CHAR_HEADING, {ped, k.Out()});
    if (h > -400 && h < 400) g.char_heading = h;
  }
  {
    static uint32_t last_weapon = ~0u;
    const uint32_t w = k.Get(GET_CURRENT_CHAR_WEAPON, {ped, k.Out()});
    if (w != last_weapon) last_weapon = w, g.weapon = int(w), g.weapon_slot = int32_t(k.Get(GET_WEAPONTYPE_SLOT, {w, k.Out()}));
  }
  g.phone_call = k.Flag(IS_MOBILE_PHONE_CALL_ONGOING, {});
  g.phone_out = k.Flag(GET_MOBILE_PHONE_TASK_SUB_TASK, {ped, k.Out()}) || g.phone_call;
  {
    k.ClearOut();
    k.Run(GET_POSITION_OF_ANALOGUE_STICKS, {0, k.Out(), k.Out() + 4, k.Out() + 8, k.Out() + 12});
    auto axis = [](uint32_t v) { return Clamp(float(int32_t(v)) / 127.0f, -1, 1); };
    float fx = axis(Rd32(k.Out() + 8)), fy = axis(Rd32(k.Out() + 12));
    const float mag = std::sqrt(fx * fx + fy * fy), dz = 0.18f;
    if (mag < dz) fx = fy = 0;
    else fx *= (mag - dz) / ((1 - dz) * mag), fy *= (mag - dz) / ((1 - dz) * mag);
    g.pad_rx = fx, g.pad_ry = fy;
  }
  g.look_behind = (g.in_car || g.in_train) && k.Flag(IS_CONTROL_PRESSED, {0, IN_VEH_LOOK_BEHIND});
  g.driveby = k.Flag(IS_PED_DOING_DRIVEBY, {ped}) ||
              (g.in_car && !g.in_train && (k.Flag(IS_CONTROL_PRESSED, {0, IN_VEH_ATTACK}) || k.Flag(IS_CONTROL_PRESSED, {0, IN_VEH_ATTACK2})));
  Vehicle(k, ped, now);
  Melee(k, player, ped);

  if (g_first_person) {
    const int after = int(S.car_fp_after + 0.5f);
    if (g.in_car && !g.in_train && InVehicles() && int32_t(k.Get(GET_FOLLOW_VEHICLE_CAM_SUBMODE, {k.Out()})) != after)
      k.Run(SET_FOLLOW_VEHICLE_CAM_SUBMODE, {uint32_t(after)});
    g.cutscene = cutscene && S.cutscenes;
    if ((!g.in_car || InVehicles() || g.exiting) && !scripted && (!cutscene || g.cutscene)) g.ped_ptr = g.me;
    if (g.ped_ptr && !g.cutscene && !g.in_car && !g.in_train) k.Run(SET_PED_ALPHA, {ped, 255});  // not faded this near
  }
  CutsceneActor(k, ped);
  BodyTurn(k, ped, !scripted, dt);

  // The head: hidden while the view is Niko's, else drawn again. Not with
  // ray-traced shadows (GTAIV_RT): their scene takes moving models only
  // from the camera's own pass, so his shadow would have no head; the eye
  // is in front of it and nothing nearer than NearClip is drawn.
  static const bool traced = [] {
    const char* rt = std::getenv("GTAIV_RT");
    return rt && (std::strcmp(rt, "shadows") == 0 || std::strcmp(rt, "reflections") == 0);
  }();
  const bool hide = g.ped_ptr && S.hide_head && !g.cutscene && !traced;
  if (hide || g_head_hidden)
    for (const uint32_t part : kHeadParts) Wr8(kDrawComponent + part, hide ? 0 : 1);
  g_head_hidden = hide;

}

// ---- the camera --------------------------------------------------------------
namespace {

// The head's seated place on the ped's root in a vehicle, with the g-force
// lean, crash jolts, Niko's head lean and the vehicle's tilt: the eye, once
// the place is known. Every frame in a vehicle, out of first person too, so
// the place is known when first person starts.
struct Seat {
  float kick_pitch = 0, kick_roll = 0, tilt_p = 0, tilt_r = 0;
  bool tilt_ok = false;
};

bool SeatPoseOk(const float* p) { return p[0] > -0.30f && p[0] < 0.30f && p[1] > -0.60f && p[1] < 0.40f && p[2] > 0.30f && p[2] < 0.90f; }
bool ParsePose(const std::string& s, float p[3]) { return std::sscanf(s.c_str(), "%f,%f,%f", &p[0], &p[1], &p[2]) == 3 && SeatPoseOk(p); }
std::string PoseText(const float p[3]) {
  char b[64];
  std::snprintf(b, sizeof b, "%.3f,%.3f,%.3f", double(p[0]), double(p[1]), double(p[2]));
  return b;
}
std::string ModelKey(uint32_t model) {
  char b[32];
  std::snprintf(b, sizeof b, "CarSeatPoses/0x%08X", model);
  return b;
}

bool SeatEye(Ctx& c, uint32_t pd, float eye[3], Seat& out) {
  static float loc[3], crash_dev[3], jx[3], jvel[3], jseen[3], prev_root[3], hl_base[2], hl_dev[2];
  static bool loc_ok = false, loc_exact = false, jseen_ok = false, hl_ok = false;
  static float acc_f = 0, acc_s = 0, lean_f = 0, lean_s = 0, crash_t = 0, crash_w = 0, speed = 0, tp = 0, tr = 0;
  static double prev_t = 0;
  static uint32_t prev_frame = 0, last_run = 0, pose_model = 0, save_frame = 0;
  static float hist[6][12], mean[6][3], var[6], saved[3], still_ref[3];
  static int hist_n = 0, var_n = 0, best_k = -1, still = 0;
  static bool saved_ok = false;
  out = Seat{};
  float rm[16];
  auto reset = [&] {
    loc_ok = loc_exact = false, lean_f = lean_s = acc_f = acc_s = 0, crash_t = crash_w = 0;
    for (int j = 0; j < 3; j++) crash_dev[j] = jx[j] = jvel[j] = 0;
    jseen_ok = hl_ok = false, hl_dev[0] = hl_dev[1] = 0, tp = tr = 0;
  };
  if (!(g.in_car || g.transition) || g.in_train || !EntityMatrix(pd, rm)) {
    reset();
    return false;
  }
  const uint32_t fc = g.frame;
  {  // a new stint in a vehicle (a gap, or the root jumped): start over
    const float x = rm[12] - prev_root[0], y = rm[13] - prev_root[1], z = rm[14] - prev_root[2];
    const bool jump = hist_n > 0 && x * x + y * y + z * z > 36;
    if (last_run == 0 || fc - last_run > 4 || jump) reset(), hist_n = var_n = 0, prev_t = 0, prev_frame = 0, speed = 0, pose_model = 0;
    last_run = fc;
  }
  if (fc != prev_frame) {
    const double t = NowSeconds();
    const float dt = prev_t > 0 ? float(t - prev_t) : 0;
    if (dt > 0.001f && dt < 0.25f) {
      const float dx = rm[12] - prev_root[0], dy = rm[13] - prev_root[1], dz = rm[14] - prev_root[2];
      speed = std::sqrt(dx * dx + dy * dy + dz * dz) / dt;
      if (g.acc_ok) acc_f = g.acc_f, acc_s = g.acc_s;
      // the lean: forward braking or crashing, outward in corners
      const float tf = Clamp(-acc_f * 0.022f, -0.04f, 0.30f), ts = Clamp(-acc_s * 0.012f, -0.10f, 0.10f);
      if (std::fabs(acc_f) > 18 || std::fabs(acc_s) > 14) crash_t = 1.6f;
      else if (crash_t > 0) crash_t -= dt;
      lean_f += (tf - lean_f) * Ease(dt, tf > lean_f ? 0.06f : 0.20f);
      lean_s += (ts - lean_s) * Ease(dt, 0.10f);
      {  // crash jolts: each new velocity jump kicks a damped spring, the head thrown the other way
        if (jseen_ok) {
          const float k = 0.55f * S.impact_shake;
          float vf = -(g.imp[0] - jseen[0]) * k, vs = -(g.imp[1] - jseen[1]) * k, vu = -(g.imp[2] - jseen[2]) * k * 0.6f;
          const float vm = std::sqrt(vf * vf + vs * vs + vu * vu);
          if (vm > 4) vf *= 4 / vm, vs *= 4 / vm, vu *= 4 / vm;
          jvel[0] += vf, jvel[1] += vs, jvel[2] += vu;
        }
        std::memcpy(jseen, g.imp, sizeof jseen), jseen_ok = true;
        const float w = 2 * kPi * 2.2f, zt = 0.42f;  // ~2 Hz, a bounce and a half
        const int n = std::min(int(dt * 240) + 1, 60);
        const float hs = dt / float(n);
        for (int i = 0; i < n; i++)
          for (int j = 0; j < 3; j++) jvel[j] += (-w * w * jx[j] - 2 * zt * w * jvel[j]) * hs, jx[j] += jvel[j] * hs;
      }
      {  // the vehicle's pitch and roll, from the root, which tilts with it
        const float fh = std::sqrt(rm[4] * rm[4] + rm[5] * rm[5]);
        float p = std::atan2(rm[6], fh), r = std::atan2(rm[2], rm[10]);
        if (!(rm[10] > 0.35f) || !(fh > 0.2f)) p = r = 0;  // rolled over: level
        p = Clamp(p, -0.6f, 0.6f), r = Clamp(r, -0.35f, 0.35f);  // bikes lean far more than a head does
        tp += (p - tp) * Ease(dt, 0.05f), tr += (r - tr) * Ease(dt, 0.05f);
      }
    }
    prev_t = t, prev_frame = fc;
    std::memcpy(prev_root, rm + 12, sizeof prev_root);
    float b[16];
    const bool bone = BoneMatrix(c, pd, b);
    for (int h = 5; h > 0; --h) std::memcpy(hist[h], hist[h - 1], sizeof hist[0]);
    {
      const int idx[12] = {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14};
      for (int j = 0; j < 12; j++) hist[0][j] = rm[idx[j]];
    }
    if (hist_n < 6) hist_n++;
    if (best_k < 0) {  // remembered between sessions, so the first vehicle starts right even at speed
      const std::string lag = Learned("Internal/CarHeadLag");
      best_k = lag.empty() ? 2 : std::clamp(std::atoi(lag.c_str()), 0, 5);
      saved_ok = ParsePose(Learned("Internal/CarSeatPose"), saved);
    }
    if (g.car_model && g.car_model != pose_model && g.in_car) {  // each model's own seated pose
      pose_model = g.car_model;
      float pm[3];
      if (ParsePose(Learned(ModelKey(pose_model)), pm) ||
          ParsePose(Learned(g.on_bike ? "Internal/BikeSeatPose" : "Internal/CarSeatPose"), pm)) {
        std::memcpy(saved, pm, sizeof saved), saved_ok = true;
        if (loc_ok && !loc_exact) std::memcpy(loc, pm, sizeof loc);
      }
    }
    if (bone) {
      float lk[6][3];  // the head on each of the last roots
      for (int k = 0; k < hist_n; k++) {
        const float* H = hist[k];
        const float dx = b[12] - H[9], dy = b[13] - H[10], dz = b[14] - H[11];
        lk[k][0] = dx * H[0] + dy * H[1] + dz * H[2];
        lk[k][1] = dx * H[3] + dy * H[4] + dz * H[5];
        lk[k][2] = dx * H[6] + dy * H[7] + dz * H[8];
      }
      if (dt > 0.001f && dt < 0.25f && g.in_car && !g.transition) {
        // Niko's head nodding and leaning against the vehicle: its quick part
        const float* H = hist[best_k < hist_n ? best_k : hist_n - 1];
        const float fu = b[4] * H[6] + b[5] * H[7] + b[6] * H[8];
        const float ru = -(b[8] * H[6] + b[9] * H[7] + b[10] * H[8]);
        const float hp = std::asin(Clamp(fu, -1, 1)), hr = std::asin(Clamp(ru, -1, 1));
        if (!hl_ok) hl_base[0] = hp, hl_base[1] = hr, hl_ok = true;
        const float kb = Ease(dt, 1.2f), kd = Ease(dt, 0.06f);
        hl_base[0] += (hp - hl_base[0]) * kb, hl_base[1] += (hr - hl_base[1]) * kb;
        hl_dev[0] += (Clamp(hp - hl_base[0], -0.12f, 0.12f) - hl_dev[0]) * kd;
        hl_dev[1] += (Clamp(hr - hl_base[1], -0.14f, 0.14f) - hl_dev[1]) * kd;
      } else if (!g.in_car || g.transition) {
        hl_ok = false, hl_dev[0] = hl_dev[1] = 0;
      }
      if (speed > 6 && hist_n == 6) {  // which old root the head bone matches: the steadiest offset
        for (int k = 0; k < 6; k++) {
          float e = 0;
          for (int j = 0; j < 3; j++) {
            const float dd = lk[k][j] - mean[k][j];
            e += dd * dd, mean[k][j] += dd * 0.05f;
          }
          var[k] = var_n ? var[k] + (e - var[k]) * 0.02f : e;
        }
        if (++var_n > 60) {
          int best = 0;
          for (int k = 1; k < 6; k++)
            if (var[k] < var[best]) best = k;
          if (best != best_k && var[best] > var[best_k] * 0.6f) best = best_k;  // only when clearly better
          if (best != best_k) {
            best_k = best;
            Learn({{"Internal/CarHeadLag", std::to_string(best)}});
            if (loc_ok && !loc_exact && best < hist_n && SeatPoseOk(lk[best])) std::memcpy(loc, lk[best], sizeof loc);
          }
        }
      }
      if (!loc_ok && g.in_car && !g.transition && hist_n >= 3) {  // the first sample in the seat
        int ks = best_k < hist_n ? best_k : hist_n - 1;
        if (saved_ok && speed > 1) {
          float bd = 1e9f;
          int kb = ks;
          for (int k = 0; k < hist_n; k++) {
            if (!SeatPoseOk(lk[k])) continue;
            const float d0 = lk[k][0] - saved[0], d1 = lk[k][1] - saved[1], d2 = lk[k][2] - saved[2];
            const float d = d0 * d0 + d1 * d1 + d2 * d2;
            if (d < bd) bd = d, kb = k;
          }
          if (bd < 0.25f * 0.25f) ks = kb;
        }
        const float* l1 = (saved_ok && speed > 1 && hist_n < 6) ? saved : lk[ks];
        if (!SeatPoseOk(l1) && saved_ok) l1 = saved;
        if (SeatPoseOk(l1)) std::memcpy(loc, l1, sizeof loc), loc_ok = true, loc_exact = speed < 1;
      }
      if (loc_ok && speed >= 1 && var_n > 60 && crash_t <= 0 && std::fabs(acc_f) < 1.5f && std::fabs(acc_s) < 1.5f) {
        const float* lc = lk[best_k < hist_n ? best_k : 1];  // refined slowly while cruising smoothly
        if (std::fabs(lc[0] - loc[0]) < 0.3f && std::fabs(lc[1] - loc[1]) < 0.3f && std::fabs(lc[2] - loc[2]) < 0.3f)
          for (int j = 0; j < 3; j++) loc[j] += (lc[j] - loc[j]) * 0.01f;
      }
      {  // a crash: follow where the head is thrown, past a small dead zone
        const float* lc = lk[best_k < hist_n ? best_k : 1];
        static const float lo[3] = {-0.40f, -0.05f, -0.30f}, hi[3] = {0.40f, 0.50f, 0.15f};
        for (int j = 0; j < 3; j++) {
          float v = loc_ok ? lc[j] - loc[j] : 0;
          v = v > 0.05f ? v - 0.05f : v < -0.05f ? v + 0.05f : 0;
          crash_dev[j] += (Clamp(v, lo[j], hi[j]) - crash_dev[j]) * 0.35f;
        }
        const float wt = crash_t > 0 ? 1.0f : 0.0f;
        crash_w += (wt - crash_w) * (wt > crash_w ? 0.4f : 0.06f);
      }
      // learned and kept only when really seated and still for half a second
      bool settled = false;
      if (speed < 1 && std::fabs(acc_f) < 1 && g.in_car && !g.transition && SeatPoseOk(lk[0])) {
        const float e0 = lk[0][0] - still_ref[0], e1 = lk[0][1] - still_ref[1], e2 = lk[0][2] - still_ref[2];
        if (e0 * e0 + e1 * e1 + e2 * e2 < 0.03f * 0.03f) {
          if (still < 1000) still++;
        } else {
          still = 0, std::memcpy(still_ref, lk[0], sizeof still_ref);
        }
        settled = still >= 30;
      } else {
        still = 0;
      }
      if (settled) {
        const float a = loc_ok && loc_exact ? 0.15f : 1.0f;
        for (int j = 0; j < 3; j++) loc[j] += (lk[0][j] - loc[j]) * a;
        loc_ok = true;
        if (!loc_exact || fc - save_frame > 600) {
          save_frame = fc;
          const std::string v = PoseText(loc);
          if (pose_model && pose_model == g.car_model)
            Learn({{g.on_bike ? "Internal/BikeSeatPose" : "Internal/CarSeatPose", v}, {ModelKey(pose_model), v}});
          else
            Learn({{g.on_bike ? "Internal/BikeSeatPose" : "Internal/CarSeatPose", v}});
          std::memcpy(saved, loc, sizeof saved), saved_ok = true;
        }
        loc_exact = true;
      }
    }
  }
  if (!loc_ok) return false;
  const float jf = Clamp(jx[0], -0.08f, 0.28f), js = Clamp(jx[1], -0.22f, 0.22f), ju = Clamp(jx[2], -0.15f, 0.08f);
  const float fwd = std::min(lean_f + crash_dev[1] * crash_w + jf, 0.50f);
  const float L[3] = {loc[0] + lean_s + crash_dev[0] * crash_w + js, loc[1] + fwd, loc[2] + crash_dev[2] * crash_w + ju};
  if (g.in_car && !g.transition) {  // the head turns with it, plus Niko's own lean and the vehicle's tilt
    const float kp = Clamp(-jx[0] * 0.65f + jx[2] * 0.35f, -0.20f, 0.20f), kr = Clamp(-jx[1] * 0.85f, -0.22f, 0.22f);
    out.kick_pitch = kp + hl_dev[0] * 0.6f * S.body_follow;
    out.kick_roll = kr + hl_dev[1] * 0.6f * S.body_follow;
    out.tilt_p = tp * S.body_follow, out.tilt_r = tr * S.body_follow, out.tilt_ok = true;
  }
  for (int i = 0; i < 3; i++) eye[i] = rm[12 + i] + rm[0 + i] * L[0] + rm[4 + i] * L[1] + rm[8 + i] * L[2];
  eye[2] += 0.06f;  // just above the head bone
  return true;
}

}  // namespace

// The finished game camera (CCamGame, `cam`), in first person moved to
// Niko's eye. On the game thread, after the camera's update.
void GtaivFirstPersonCamera(Ctx& c, uint32_t cam) {
  if (!On()) return;
  Seat seat;
  float seat_eye[3];
  if (!g_first_person || !g.ped_ptr || g.cutscene) {
    if (g.in_car && !g.in_train && g.me) SeatEye(c, g.me, seat_eye, seat);  // learn the seat in third person too
    g_view.ok = g_view.aiming = false;
    return;
  }
  const uint32_t pd = g.ped_ptr;
  float d[22];  // the frame: right 0, forward 4, up 8, position 12, fov 20, near 21
  for (int i = 0; i < 22; i++) d[i] = RdF32(cam + 0x10 + 4 * i);
  const float in_f[3] = {d[4], d[5], d[6]}, in_pos[3] = {d[12], d[13], d[14]}, in_up_z = d[10];
  const int vi = g.in_train ? 2 : g.in_car ? 1 : 0;
  static double last = 0;
  const double now = NowSeconds();
  const float dt = last > 0 ? float(std::min(now - last, 0.25)) : 0;
  last = now;

  // The eye: the head bone on foot; in a vehicle the seated place on the
  // root (or the root, never below the head bone: getting off a train).
  float head[16], h[3];
  const bool head_ok = BoneMatrix(c, pd, head);
  bool have_eye = false;
  if (g.in_car || g.in_train) {
    float rm[16];
    if (EntityMatrix(pd, rm)) {
      h[0] = rm[12], h[1] = rm[13], h[2] = rm[14] + 0.55f;
      if (head_ok && head[14] > h[2]) h[2] = head[14];
      have_eye = true;
    }
  }
  if (!have_eye && head_ok) h[0] = head[12], h[1] = head[13], h[2] = head[14], have_eye = true;
  if (!have_eye) return;
  if (SeatEye(c, pd, seat_eye, seat)) std::memcpy(h, seat_eye, sizeof h);
  // Getting out: the head bone from the exit's start, as getting in follows
  // it (the seated place on the root would jump to the door with the root),
  // at the on-foot eye height.
  const bool exit_head = g.exiting && head_ok;
  if (exit_head) h[0] = head[12], h[1] = head[13], h[2] = head[14] + 0.06f;
  h[2] += S.eye_height[exit_head ? 0 : vi];

  // While aiming on foot (the aim camera under the game camera) the view is
  // the game camera's own as it came (the aim camera's: the middle of the
  // screen is where shots go), eased in over 80 ms, and the eye on its ray.
  static float off_yaw = 0, off_pitch = 0, eye_w = 0, shift[3];
  static bool aim_was = false;
  const bool melee_fight = g.melee_target && (g.weapon_slot == 0 || g.weapon_slot == 1);
  const uint32_t aim_cam =
      S.aim_align && vi == 0 && !g.ragdoll && !g.transition && !melee_fight ? ChildCamera(c, cam, kAimCameraType) : 0;
  bool aim = aim_cam != 0;

  if (aim && std::fabs(in_f[0] * in_f[0] + in_f[1] * in_f[1] + in_f[2] * in_f[2] - 1) > 0.1f) aim = false;
  if (Log() && aim != aim_was) std::fprintf(stderr, "first person: aiming %d\n", aim);
  const float ek = std::exp(-dt / 0.08f);

  // The mouse looks on top in vehicles (and on foot without the game camera).
  const bool upright = in_up_z > -0.20f;  // not the idle camera's roll
  if (vi != 0 || !S.follow_foot_cam) {
    if (aim) g_look.frame = g.frame;  // the aim camera owns the look
    else g_look.Take(upright);
  } else {
    g_look.Reset();
  }

  // The view's yaw and pitch.
  float R[3], F[3], U[3];
  float base_yaw = 0, base_pitch = 0;
  const float game_yaw = std::atan2(-in_f[0], in_f[1]), game_pitch = std::asin(Clamp(in_f[2], -1, 1));
  const float max_pitch = S.max_pitch_deg * kDeg;
  const bool bone_rot = (g.ragdoll || g.transition) && head_ok;
  if (bone_rot) {
    // the head bone's own rotation: its y row looks, its z row is the left
    F[0] = head[4], F[1] = head[5], F[2] = head[6];
    R[0] = -head[8], R[1] = -head[9], R[2] = -head[10];
  } else if (vi != 0) {
    base_yaw = (vi == 1 && g.veh_heading_ok ? g.veh_heading : g.char_heading) * kDeg;
  } else {
    static float seed_yaw = 0;
    static bool seeded = false;
    if (S.follow_foot_cam) {
      if (upright) base_yaw = game_yaw, base_pitch = game_pitch + S.foot_pitch_off_deg * kDeg;
      seed_yaw = base_yaw, seeded = true;
    } else {
      if (!seeded) seed_yaw = g.char_heading * kDeg, seeded = true;
      base_yaw = seed_yaw;
    }
    // the melee view: the opponent near the middle (never past 22% sideways,
    // 25% up or down; beyond 4% eased back to the centre in a second)
    static float v_yaw = 0, v_pitch = 0, m_w = 0;
    static bool v_ok = false;
    static uint32_t v_last = 0;
    bool have = false;
    float tp[3];
    if (g.melee_target) {
      float bm[16], pm[16];
      const bool pm_ok = EntityMatrix(g.melee_target, pm);
      if (pm_ok && BoneMatrix(c, g.melee_target, bm) && std::fabs(bm[12] - pm[12]) < 3 && std::fabs(bm[13] - pm[13]) < 3 &&
          std::fabs(bm[14] - pm[14]) < 3)
        tp[0] = bm[12], tp[1] = bm[13], tp[2] = bm[14] - 0.15f, have = true;  // a bit below the head: the face
      else if (pm_ok)
        tp[0] = pm[12], tp[1] = pm[13], tp[2] = pm[14] + 0.45f, have = true;
    }
    if (have) {
      const float dx = tp[0] - h[0], dy = tp[1] - h[1], dz = tp[2] - h[2];
      const float ty = std::atan2(-dx, dy), tpch = Clamp(std::atan2(dz, std::sqrt(dx * dx + dy * dy)), -1, 0.7f);
      if (!v_ok || g.melee_target != v_last) {
        if (!v_ok) v_yaw = base_yaw, v_pitch = base_pitch;
        v_ok = true, v_last = g.melee_target;
      }
      const float vf = (d[20] > 10 && d[20] < 120 ? d[20] : 45) * kDeg;
      const float half_v = vf * 0.5f, half_h = std::atan(std::tan(half_v) * 1.7778f);
      const float kc = Ease(dt, 0.35f), box_h = 0.22f, box_v = 0.25f, dead = 0.04f;
      const float ex = WrapPi(ty - v_yaw), nx = ex / half_h;
      if (nx > box_h) v_yaw = WrapPi(ty - box_h * half_h);
      else if (nx < -box_h) v_yaw = WrapPi(ty + box_h * half_h);
      else if (nx > dead || nx < -dead) v_yaw = WrapPi(v_yaw + ex * kc);
      const float ey = tpch - v_pitch, ny = ey / half_v;
      if (ny > box_v) v_pitch = tpch - box_v * half_v;
      else if (ny < -box_v) v_pitch = tpch + box_v * half_v;
      else if (ny > dead || ny < -dead) v_pitch += ey * kc;
    } else {
      v_ok = false, v_last = 0;
    }
    m_w += ((have ? 1.0f : 0.0f) - m_w) * Ease(dt, have ? 0.2f : 0.45f);
    if (m_w > 0.001f) base_yaw += WrapPi(v_yaw - base_yaw) * m_w, base_pitch += (v_pitch - base_pitch) * m_w;
    if (aim) {
      if (!aim_was) off_yaw = WrapPi(base_yaw - game_yaw), off_pitch = base_pitch - game_pitch, aim_was = true;
      off_yaw *= ek, off_pitch *= ek;
      base_yaw = WrapPi(game_yaw + off_yaw), base_pitch = game_pitch + off_pitch;
    } else {
      base_pitch = Clamp(base_pitch, -max_pitch, max_pitch);
    }
  }
  if (aim) eye_w += (1 - eye_w) * (1 - ek);
  else aim_was = false, eye_w *= ek;
  g_view.aiming = aim != 0;

  // The right stick in a vehicle turns the head and springs back once let go.
  static float car_yaw = 0, car_pitch = 0, idle = 0;
  const bool seated = g.in_car || g.in_train || g.transition;
  if (seated && !g.paused && dt > 0) {
    const float rx = g.pad_rx, ry = g.pad_ry, cx = rx * std::fabs(rx), cy = ry * std::fabs(ry);  // fine near the centre
    car_yaw -= cx * S.car_stick_speed * dt;
    car_pitch -= cy * S.car_stick_speed * 0.6f * dt * (S.pad_invert_y ? -1 : 1);
    const float max_l = (g.transition ? 20 : S.car_look_left_deg) * kDeg, max_r = (g.transition ? 20 : S.car_look_right_deg) * kDeg;
    car_yaw = Clamp(car_yaw, -max_r, max_l), car_pitch = Clamp(car_pitch, -0.70f, 0.70f);  // + yaw: left
    idle = std::fabs(rx) < 0.01f && std::fabs(ry) < 0.01f ? idle + dt : 0;
    if (S.car_auto_center && idle > 0.6f && !g.driveby) {
      const float kk = std::exp(-dt / 0.25f);
      car_yaw *= kk, car_pitch *= kk;
    }
  } else if (!seated) {
    car_yaw = car_pitch = idle = 0;
  }
  float extra_yaw = 0, extra_pitch = 0;
  if (seated) {
    if (g.look_behind && !g.driveby && !g.transition) extra_yaw = kPi;  // the rear window
    else extra_yaw = car_yaw, extra_pitch = car_pitch;
  }

  // The frame: the base turned by the looks.
  if (!bone_rot) {
    F[0] = -std::sin(base_yaw), F[1] = std::cos(base_yaw), F[2] = 0;
    R[0] = std::cos(base_yaw), R[1] = std::sin(base_yaw), R[2] = 0;
  }
  const float use_yaw = g_look.yaw + extra_yaw;
  const float use_pitch = Clamp((bone_rot ? 0 : base_pitch) + g_look.pitch + extra_pitch, -1.40f, 1.40f);
  {
    const float cy = std::cos(use_yaw), sy = std::sin(use_yaw);
    float x = R[0] * cy - R[1] * sy, y = R[0] * sy + R[1] * cy;
    R[0] = x, R[1] = y;
    x = F[0] * cy - F[1] * sy, y = F[0] * sy + F[1] * cy;
    F[0] = x, F[1] = y;
  }
  if (use_pitch != 0) {
    const float cp = std::cos(use_pitch), sp = std::sin(use_pitch);
    const float ux = R[1] * F[2] - R[2] * F[1], uy = R[2] * F[0] - R[0] * F[2], uz = R[0] * F[1] - R[1] * F[0];
    F[0] = F[0] * cp + ux * sp, F[1] = F[1] * cp + uy * sp, F[2] = F[2] * cp + uz * sp;
  }
  U[0] = R[1] * F[2] - R[2] * F[1], U[1] = R[2] * F[0] - R[0] * F[2], U[2] = R[0] * F[1] - R[1] * F[0];
  Normalize(U);
  R[0] = F[1] * U[2] - F[2] * U[1], R[1] = F[2] * U[0] - F[0] * U[2], R[2] = F[0] * U[1] - F[1] * U[0];
  Normalize(R);

  // Rigid turns of the whole frame: the vehicle's tilt (about its right
  // axis, then its nose, so looking aside stays right), crash jolts and
  // Niko's head lean, and on foot the head's sway.
  float kick_pitch = seat.kick_pitch, kick_roll = seat.kick_roll;
  if (seat.tilt_ok && vi == 1 && g.veh_heading_ok && (seat.tilt_p != 0 || seat.tilt_r != 0)) {
    const float y = g.veh_heading * kDeg, rc[3] = {std::cos(y), std::sin(y), 0};
    float fc[3] = {-std::sin(y), std::cos(y), 0};
    RotAbout(R, rc, seat.tilt_p), RotAbout(F, rc, seat.tilt_p), RotAbout(U, rc, seat.tilt_p), RotAbout(fc, rc, seat.tilt_p);
    RotAbout(R, fc, -seat.tilt_r), RotAbout(F, fc, -seat.tilt_r), RotAbout(U, fc, -seat.tilt_r);
  }
  {  // the quick part of the head bone's nod and tilt (walking, running, a punch), not while the view swings
    static float sw_b[2], sw_d[2], sw_w = 0, prev_f[3] = {0, 1, 0}, rate = 0;
    static bool sw_ok = false;
    if (dt > 0) {
      const float dd = Clamp(F[0] * prev_f[0] + F[1] * prev_f[1] + F[2] * prev_f[2], -1, 1);
      rate += (std::acos(dd) / dt - rate) * Ease(dt, 0.08f);
      std::memcpy(prev_f, F, sizeof prev_f);
    }
    const bool on = vi == 0 && head_ok && !aim && !g.ragdoll && !bone_rot && S.sway_on && S.sway > 0 && rate < 1.2f;
    if (vi == 0 && head_ok) {
      if (dt > 0) {
        const float hp = std::asin(Clamp(head[6], -1, 1)), hr = std::asin(Clamp(-head[10], -1, 1));
        if (!sw_ok) sw_b[0] = hp, sw_b[1] = hr, sw_ok = true;
        const float kb = Ease(dt, 0.30f), kd = Ease(dt, 0.04f);
        sw_b[0] += (hp - sw_b[0]) * kb, sw_b[1] += (hr - sw_b[1]) * kb;
        sw_d[0] += (Clamp(hp - sw_b[0], -0.12f, 0.12f) - sw_d[0]) * kd;
        sw_d[1] += (Clamp(hr - sw_b[1], -0.12f, 0.12f) - sw_d[1]) * kd;
      }
    } else {
      sw_ok = false, sw_d[0] = sw_d[1] = 0;
    }
    sw_w += ((on ? 1.0f : 0.0f) - sw_w) * Ease(dt, 0.15f);
    if (sw_w > 0.001f) kick_pitch += sw_d[0] * S.sway * sw_w, kick_roll += sw_d[1] * S.sway * sw_w;
  }
  if (kick_pitch != 0) {
    const float rk[3] = {R[0], R[1], R[2]};
    RotAbout(F, rk, kick_pitch), RotAbout(U, rk, kick_pitch);
  }
  if (kick_roll != 0) {
    const float fk[3] = {F[0], F[1], F[2]};
    RotAbout(R, fk, -kick_roll), RotAbout(U, fk, -kick_roll);
  }
  for (int i = 0; i < 3; i++) d[i] = R[i], d[4 + i] = F[i], d[8 + i] = U[i];
  g_view.yaw = std::atan2(-F[0], F[1]), g_view.pitch = std::asin(Clamp(F[2], -1, 1)), g_view.ok = true;

  // The eye, forward: on foot along the level view, further (a little
  // higher) looking down so you see your body (not with the phone or a gun
  // in hand); in a vehicle the same, less (on a bike along the view), and
  // looking right leans toward the middle, left toward the window.
  {
    const float hxy = std::sqrt(F[0] * F[0] + F[1] * F[1]);
    const float fx = hxy > 1e-3f ? F[0] / hxy : 0, fy = hxy > 1e-3f ? F[1] / hxy : 0;
    const float down = std::max(-F[2], 0.0f);
    static float dw = 0;
    if (vi == 0) {
      dw += ((g.phone_out || aim ? 0.0f : 1.0f) - dw) * 0.1f;
      const float push = S.eye_forward[0] + down * 0.20f * dw;
      d[12] = h[0] + fx * push, d[13] = h[1] + fy * push, d[14] = h[2] + down * 0.03f * dw;
    } else {
      const float efw = S.eye_forward[vi] + (g.phone_call ? 0.12f : 0);  // the phone at the ear: in front of the hand
      if (vi == 1 && !g.on_bike) {
        const float push = efw + down * 0.15f;
        d[12] = h[0] + fx * push, d[13] = h[1] + fy * push, d[14] = h[2] + down * 0.04f;
      } else {
        d[12] = h[0] + F[0] * efw, d[13] = h[1] + F[1] * efw, d[14] = h[2] + F[2] * efw;
      }
      if (vi == 1 && g.veh_heading_ok && !g.look_behind && car_yaw != 0) {
        const float yv = g.veh_heading * kDeg;
        const float lean = car_yaw < 0 ? S.lean_right * std::min(-car_yaw / std::max(S.car_look_right_deg * kDeg, 0.1f), 1.0f)
                                       : -S.lean_left * std::min(car_yaw / std::max(S.car_look_left_deg * kDeg, 0.1f), 1.0f);
        d[12] += std::cos(yv) * lean, d[13] += std::sin(yv) * lean;
      }
    }
  }
  // AimSide center: the aim camera put where the eye is (its frame's
  // position, +40, along the same direction), so the shots, which go along
  // its ray, start from the eye; the eye stays on the head. AimSide game:
  // the eye moves onto the aim camera's ray instead (over the shoulder).
  const bool aim_from_eye = aim_cam && S.aim_side == 0;
  if (aim_from_eye)
    for (int i = 0; i < 3; i++) WrF32(aim_cam + 0x40 + 4 * i, d[12 + i]);
  // The eye on the aim ray: slid across onto it (the part of the aim
  // camera's offset across the view: what is left while the offset moves),
  // then per weapon along it.
  if (aim && S.aim_parallax && !aim_from_eye) {
    const float dx = in_pos[0] - d[12], dy = in_pos[1] - d[13], dz = in_pos[2] - d[14];
    const float along = dx * F[0] + dy * F[1] + dz * F[2];
    const float sx = dx - along * F[0], sy = dy - along * F[1], sz = dz - along * F[2];
    if (sx * sx + sy * sy + sz * sz < 4) shift[0] = sx, shift[1] = sy, shift[2] = sz;
  }
  if (aim_from_eye) shift[0] = shift[1] = shift[2] = 0;
  if (S.aim_parallax && eye_w > 0.001f)
    for (int i = 0; i < 3; i++) d[12 + i] += shift[i] * eye_w;
  if (eye_w > 0.001f && g.weapon_slot >= 0 && g.weapon_slot < 16) {
    const float af = S.aim_fwd_slot[g.weapon_slot] * eye_w;
    d[12] += F[0] * af, d[13] += F[1] * af, d[14] += F[2] * af;
  }

  // Drive-bys aim along CCamFollowVehicle: point it where the view does.
  if (vi == 1 && S.aim_align && g.driveby)
    if (const uint32_t veh_cam = ChildCamera(c, cam, kFollowVehicleType)) {
      WrF32(veh_cam + 0x190, g_view.pitch), WrF32(veh_cam + 0x194, g_view.yaw);
      WrF32(veh_cam + 0x1A8, g_view.pitch), WrF32(veh_cam + 0x1AC, g_view.yaw);
    }

  // The field of view: never wider than the game's level one (on foot taken
  // while looking level, in a vehicle the narrowest since getting in);
  // narrower (aiming, a scope) kept; BaseFov, FovBoost.
  {
    static float base_fov = 0;
    static int base_ctx = -1;
    const float fov = d[20];
    if (vi != 0) {
      if (base_ctx != vi || fov < base_fov) base_fov = fov;
    } else if (base_ctx != 0 || base_fov <= 0 || std::fabs(in_f[2]) < 0.17f) {
      base_fov = fov;
    }
    base_ctx = vi;
    float out = std::min(fov, base_fov);
    if (vi == 0 && S.base_fov > 1) out += S.base_fov - base_fov;
    out += S.fov_boost[vi];
    if (out > 5 && out < 140) d[20] = out;
  }
  if (d[21] > 0.005f && d[21] < 1 && S.near_clip > d[21]) d[21] = S.near_clip;
  for (int i = 0; i < 22; i++) WrF32(cam + 0x10 + 4 * i, d[i]);
}

// After CCamera::Process copies the final frame (movss xmm0, [00EDF3A8]):
// a cutscene in first person, from the actor's eye, the direction seeded
// from the cutscene's first shot and then moved only by the mouse (so the
// view stays through the shots' cuts).
void hook_009DDA67(Ctx& c) {
  LoadSs(c.xmm[0], RdF32(0x00EDF3A8));
  static bool seeded = false;
  static float seed_yaw = 0;
  if (!On() || !g_first_person || !g.cutscene || !g.cs_pos_ok) {
    seeded = false;
    return;
  }
  const uint32_t f = kFinalFrame;
  if (!seeded) seed_yaw = std::atan2(-RdF32(f + 0x10), RdF32(f + 0x14)), seeded = true, g_look.Reset();
  g_look.Take(true);
  float R[3], F[3], U[3];
  YawPitchFrame(seed_yaw + g_look.yaw, g_look.pitch, R, F, U);
  for (int i = 0; i < 3; i++) {
    WrF32(f + 4 * i, R[i]), WrF32(f + 0x10 + 4 * i, F[i]), WrF32(f + 0x20 + 4 * i, U[i]);
    WrF32(f + 0x30 + 4 * i, g.cs_pos[i] + (i == 2 ? 0.60f : 0.0f));
  }
  const float near_clip = RdF32(f + 0x54);
  if (near_clip > 0.005f && near_clip < 1 && S.near_clip > near_clip) WrF32(f + 0x54, S.near_clip);
}

bool GtaivFirstPersonOverlay(FirstPersonOverlay* out) {
  std::lock_guard<std::mutex> lock(g_overlay_mu);
  if (!g_overlay.message.empty() && NowSeconds() > g_message_until) g_overlay.message.clear();
  if (!g_overlay.menu && g_overlay.message.empty()) return false;
  *out = g_overlay;
  return true;
}

}  // namespace recomp::gen
