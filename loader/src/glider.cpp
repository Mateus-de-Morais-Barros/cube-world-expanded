// Cube World Expanded - hang glider that goes where the camera points
//
// Addresses explained in docs/cube-exe.md. In the original the glider has one horizontal speed
// (6 x 0x43F770(skill): 10.6 at level 1, 18 at 10) and sinks faster and faster; holding SPACE only
// stops the fall. Here, before each world update, the velocity is ours: it turns to the camera,
// diving gains speed, climbing spends it, and SPACE (which already uses the stamina, 5 s of it)
// pushes the glider up to GliderBoost times its cruise speed, upwards too.
// The game still does the rest: collisions, wind, crashing into walls, landing, the stamina.
#include "gameapi.h"
#include <algorithm>

namespace cwe {
using namespace game;

enum : unsigned {
    kPitch = 0x28, kBank = 0x2C, kYaw = 0x30, kVelocity = 0x34, kAccel = 0x40, kTouch = 0x5C, kState = 0x124, kRoll = 0x128, kStun = 0x12C,
    kGlideSkill = 0x1144, kStamina = 0x1194,
};
enum { kGliding = 0x10 };
static const float kPi = 3.14159265f;

typedef float(__cdecl * SkillSpeed_t)(int skill);
static bool g_flying = false;
static float g_velocity[3];  // what we gave the game in the last update

// The game limits the horizontal speed to this value x6 while gliding; while we fly, no limit.
static float __cdecl Hook_GlideSpeed(int skill) {
    float value = ((SkillSpeed_t)Addr(0x43F770))(skill);
    return g_flying && value > 0 ? 40.0f : value;
}

void GliderBeforeTick(void* world, int ms) {
    bool was = g_flying;
    g_flying = false;
    if (!Cfg().freeGlider || ms <= 0 || ms > 1000 || !Gc() || world != World() || StrategyOn()) return;
    void* p = Player();
    if (!p || Field<void*>(world, 0xB8) != p) return;
    unsigned short state = Field<unsigned short>(p, kState);
    if (!(state & kGliding) || (Field<int>(p, kTouch) & 2) || Field<float>(p, kLife) <= 0 || Field<int>(p, kStun) > 0 || Field<int>(p, kRoll) > 0) return;
    // On the ground it stays the game's (SPACE jumps), unless SPACE is held looking up: takes off.
    bool space = Field<unsigned char>(Gc(), 0x12) != 0, ground = (Field<int>(p, kTouch) & 1) != 0;
    if (ground && !(space && Field<float>(Gc(), 0x1A4) < 88 && Field<float>(p, kStamina) > 0.1f)) return;
    float cruise = 6.0f * ((SkillSpeed_t)Addr(0x43F770))(Field<int>(p, kGlideSkill));
    if (cruise <= 0) return;
    g_flying = true;

    float dt = std::min(ms, 100) / 1000.0f, *v = &Field<float>(p, kVelocity), now[3] = { v[0], v[1], v[2] };
    // Gravity and wind change little per update; a big difference is a collision, and that one stays.
    if (was) {
        float dx = v[0] - g_velocity[0], dy = v[1] - g_velocity[1], dz = v[2] - g_velocity[2];
        float gave = sqrtf(g_velocity[0] * g_velocity[0] + g_velocity[1] * g_velocity[1] + g_velocity[2] * g_velocity[2]);
        if (sqrtf(dx * dx + dy * dy + dz * dz) < 1.5f + gave * 0.3f) memcpy(now, g_velocity, sizeof(now));
    }
    if (ground) { now[0] = now[1] = 0; now[2] = 10; }
    float speed = sqrtf(now[0] * now[0] + now[1] * now[1] + now[2] * now[2]);

    // Where the camera looks: +0x1A4 = 90 level, 180 straight down; forward = (sin yaw, -cos yaw).
    float tilt = Field<float>(Gc(), 0x1A4) * kPi / 180, yaw = Field<float>(Gc(), 0x1AC) * kPi / 180;
    float to[3] = { sinf(tilt) * sinf(yaw), -sinf(tilt) * cosf(yaw), cosf(tilt) };
    bool boost = space && Field<float>(p, kStamina) > 0;
    if (!boost && speed < cruise * 0.7f) to[2] -= (1.0f - speed / (cruise * 0.7f)) * 1.3f;  // too slow to stay up

    float turn = 1.0f - expf(-dt * (boost ? 5.0f : 3.5f)), dir[3], length = 0;
    for (int i = 0; i < 3; ++i) {
        dir[i] = speed > 0.1f ? now[i] / speed : to[i];
        dir[i] += (to[i] - dir[i]) * turn;
        length += dir[i] * dir[i];
    }
    length = sqrtf(length);
    if (length < 0.01f) { memcpy(dir, to, sizeof(dir)); length = 1; }
    for (float& d : dir) d /= length;

    // Drag holds the cruise speed in a glide of 6 degrees; a steep dive reaches 2.5 to 3 times it.
    const float kGravity = 14.0f, kGlide = 0.1045f;
    float fast = cruise * Cfg().gliderBoost;
    if (boost && speed < fast) speed += (fast - speed) * (1.0f - expf(-dt * 2.5f));
    else speed += (-kGravity * dir[2] - kGravity * kGlide * (speed / cruise) * (speed / cruise)) * dt;
    if (Field<unsigned char>(Gc(), 0x0C)) speed -= speed * 0.8f * dt;  // S brakes
    speed = std::max(1.0f, std::min(speed, 70.0f));

    for (int i = 0; i < 3; ++i) v[i] = g_velocity[i] = dir[i] * speed;
    memset(&Field<float>(p, kAccel), 0, 12);

    // The body follows the flight: facing it, nose up or down, leaning into the turns.
    float level = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
    float ease = 1.0f - expf(-dt * 8.0f), facing = 0;
    if (level > 0.05f) {
        facing = fmodf(atan2f(dir[0], -dir[1]) * 180 / kPi - 180.0f - Field<float>(p, kYaw), 360.0f);
        if (facing > 180) facing -= 360;
        if (facing < -180) facing += 360;
        Field<float>(p, kYaw) += facing * ease;
    }
    static float pitch = 0, bank = 0;
    if (!was) pitch = bank = 0;
    pitch += (atan2f(dir[2], level) * 180 / kPi * 0.8f - pitch) * ease;
    float lean = to[0] * -dir[1] + to[1] * dir[0];  // sine of the turn still to make
    bank += (lean * -40.0f - bank) * ease;
    Field<float>(p, kPitch) = pitch;
    Field<float>(p, kBank) = bank;
}

void InstallGlider() {
    Log("Asa delta: velocidade=%s", PatchCallSite(0x61947F, 0x43F770, (void*)Hook_GlideSpeed) ? "ok" : "FALHOU");
}

} // namespace cwe
