// Cube World Expanded - world generation hooks (resource clusters)
//
// In Cube.exe (alpha build 2013-07-20), World::PopulateZone (0x005E4850, called from
// 0x0046ACD1) populates every newly generated 256x256 zone and pushes SpawnData* (0x10F0
// bytes) into zone->spawns (std::vector<SpawnData*> at zone + 0x18).
//
// Harvestable bushes, plants, herbs, cacti and ore deposits are all SpawnData entries with
// hostility (+0x28) == 6, level (+0x34) == 1, hp (+0xF58) == 25.0f, and type (+0x2C):
//   0x78 bush             0x79 snow-bush       0x7A berry-bush
//   0x7B cotton-plant     0x7C scrub/green     0x7D cobwebscrub
//   0x7E fire-scrub       0x7F ginseng         0x80 cactus
//   0x83 gold deposit     0x84 iron deposit    0x85 silver deposit
//   0x86 sandstone dep.   0x87 emerald dep.    0x88 sapphire dep.
//   0x89 ruby deposit     0x8A diamond dep.    0x8B ice crystal dep.
//
// We hook PopulateZone at 0x5EC653, right before its last pass over zone->spawns (0x5ED2C6), in
// which the game gives every spawn its unique id (+0x48), its model/appearance (0x43F7C0) and its
// stats (0x5C7730). Our extra nodes must be in the list by then: a spawn without an id becomes
// creature 0, and 0 means "no creature" everywhere else in the game (every creature that refers
// to "none" then follows that one).
// The id is (zoneY << 24) + (zoneX << 8) + index (0x5C0120), so a zone holds at most 256 spawns;
// more would reuse ids of the next zone. Extras go at the end, so original ids do not change.
// The zone is not in the world's zone table yet (that happens at 0x5EE05A), so no other thread
// sees it, and terrain lookups receive it as their last argument (the "zone hint" the game
// itself uses in this function).
#include "common.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace cwe {

static const ULONG_PTR kImageBase        = 0x400000;
static const ULONG_PTR kBeforeFinish     = 0x5EC653;  // lea esi,[edi+18h]; edi = Zone*, World* at [ebp-12E0h]
static const ULONG_PTR kFnGetField       = 0x4347A0;  // void* thiscall(World*, int bx, int by, Zone* hint)
static const ULONG_PTR kFnGetBlock       = 0x42F7E0;  // void* thiscall(World*, int bx, int by, int bz, Zone* hint)
static const ULONG_PTR kFnGameNew        = 0x68D668;  // void* cdecl(size_t)
static const ULONG_PTR kFnSpawnDataCtor  = 0x5ADB20;  // void* thiscall(void*)
static const ULONG_PTR kFnVecPushBack    = 0x66ADD0;  // void  thiscall(vector<void*>*, void**)

static const size_t kSpawnDataSize       = 0x10F0;
static const int    kZoneSizeBlocks      = 256;
static const int    kMaxClusterCap       = 12;
static const size_t kMaxSpawnsPerZone    = 256;  // the id has 8 bits for the index

typedef void*(__thiscall * GetField_t)(void* world, int bx, int by, void* zoneHint);
typedef void*(__thiscall * GetBlock_t)(void* world, int bx, int by, int bz, void* zoneHint);
typedef void*(__cdecl * GameNew_t)(size_t size);
typedef void*(__thiscall * SpawnDataCtor_t)(void* self);
typedef void (__thiscall * VecPushBack_t)(void* vec, void** valuePtr);

struct GameVec {
    uint8_t** begin;
    uint8_t** end;
    uint8_t** cap;
};

static ULONG_PTR        g_delta = 0;
static GetField_t       fn_GetField = nullptr;
static GetBlock_t       fn_GetBlock = nullptr;
static GameNew_t        fn_GameNew = nullptr;
static SpawnDataCtor_t  fn_SpawnDataCtor = nullptr;
static VecPushBack_t    fn_VecPushBack = nullptr;

static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }

static bool IsBushOrPlant(int type) {
    return type >= 0x78 && type <= 0x80;
}

static bool IsOreDeposit(int type) {
    return type >= 0x83 && type <= 0x8B;
}

static bool IsSolidGround(uint8_t blockType) {
    // 0 = air, 2 = water
    return blockType != 0 && blockType != 2;
}

static uint8_t GetBlockType(void* world, void* zone, int bx, int by, int bz) {
    uint8_t* blk = (uint8_t*)fn_GetBlock(world, bx, by, bz, zone);
    if (!blk) return 0;
    return blk[3] & 0x1F;
}

static uint32_t HashSeed(int zoneX, int zoneY, int bx, int by, int bz, int type) {
    uint32_t h = (uint32_t)zoneX * 374761393u + (uint32_t)zoneY * 668265263u;
    h ^= (uint32_t)bx * 2246822519u;
    h ^= (uint32_t)by * 3266489917u;
    h ^= (uint32_t)bz * 668265263u;
    h ^= (uint32_t)type * 374761393u;
    h ^= h >> 13;
    h *= 1274126177u;
    h ^= h >> 16;
    return h ? h : 1u;
}

static uint32_t RandNext(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static bool FindSurfaceZ(void* world, void* zone, int bx, int by, int srcBZ, int* outBZ) {
    uint8_t* field = (uint8_t*)fn_GetField(world, bx, by, zone);
    if (!field) return false;
    int bz = *(int32_t*)(field + 0x14);
    for (int step = 0; step < 64; ++step, ++bz) {
        uint8_t t = GetBlockType(world, zone, bx, by, bz);
        if (t == 0 || t == 2) break;
    }
    // Must be open air right above solid ground (not underwater, not in a steep cliff/ravine).
    if (GetBlockType(world, zone, bx, by, bz) != 0) return false;
    if (!IsSolidGround(GetBlockType(world, zone, bx, by, bz - 1))) return false;
    if (abs(bz - srcBZ) > 4) return false;
    *outBZ = bz;
    return true;
}

static bool FindDepositZ(void* world, void* zone, int bx, int by, int srcBZ, int* outBZ) {
    // Ore deposits can spawn inside caves, so search tightly around the original Z.
    static const int kOffsets[] = { 0, -1, 1, -2, 2 };
    for (int dz : kOffsets) {
        int bz = srcBZ + dz;
        if (bz <= 0) continue;
        if (GetBlockType(world, zone, bx, by, bz) == 0 && IsSolidGround(GetBlockType(world, zone, bx, by, bz - 1))) {
            *outBZ = bz;
            return true;
        }
    }
    return false;
}

static uint8_t* CreateResourceSpawn(int bx, int by, int bz, int hostility, int type, int level, float hp, uint32_t& rng) {
    uint8_t* obj = (uint8_t*)fn_GameNew(kSpawnDataSize);
    if (!obj) return nullptr;
    fn_SpawnDataCtor(obj);
    *(int64_t*)(obj + 0x10)  = ((int64_t)bx << 16) + 0x8000;
    *(int64_t*)(obj + 0x18)  = ((int64_t)by << 16) + 0x8000;
    *(int64_t*)(obj + 0x20)  = ((int64_t)bz << 16);
    *(int32_t*)(obj + 0x28)  = hostility;
    *(int32_t*)(obj + 0x2C)  = type;
    *(int32_t*)(obj + 0x34)  = level;
    *(float*)  (obj + 0x54)  = (float)(RandNext(rng) % 360);
    *(float*)  (obj + 0xF58) = hp;
    return obj;
}

static void ExpandResourceClusters(void* world, uint8_t* zone, int zoneX, int zoneY) {
    const Config& c = Cfg();
    if (!c.resourceClusters || c.clusterChance <= 0 || (!c.clusterBushes && !c.clusterOres)) return;

    int chance = c.clusterChance > 100 ? 100 : c.clusterChance;
    int minExtra = c.clusterMin < 1 ? 1 : (c.clusterMin > kMaxClusterCap ? kMaxClusterCap : c.clusterMin);
    int maxExtra = c.clusterMax < minExtra ? minExtra : (c.clusterMax > kMaxClusterCap ? kMaxClusterCap : c.clusterMax);
    int radius = c.clusterRadius < 2 ? 2 : (c.clusterRadius > 16 ? 16 : c.clusterRadius);

    GameVec* spawns = (GameVec*)(zone + 0x18);
    if (!spawns->begin || spawns->end <= spawns->begin) return;

    // Snapshot initial count so we never re-process nodes added by this loop.
    size_t origCount = (size_t)(spawns->end - spawns->begin);
    int minBX = zoneX * kZoneSizeBlocks + 2;
    int maxBX = zoneX * kZoneSizeBlocks + (kZoneSizeBlocks - 3);
    int minBY = zoneY * kZoneSizeBlocks + 2;
    int maxBY = zoneY * kZoneSizeBlocks + (kZoneSizeBlocks - 3);

    size_t room = origCount < kMaxSpawnsPerZone ? kMaxSpawnsPerZone - origCount : 0;
    int addedInZone = 0;

    for (size_t i = 0; i < origCount; ++i) {
        uint8_t* src = spawns->begin[i];
        if (!src) continue;
        int hostility = *(int32_t*)(src + 0x28);
        if (hostility != 6) continue;
        int type = *(int32_t*)(src + 0x2C);
        bool bush = IsBushOrPlant(type);
        bool ore  = IsOreDeposit(type);
        if (bush && !c.clusterBushes) continue;
        if (ore  && !c.clusterOres)   continue;
        if (!bush && !ore) continue;

        int srcBX = (int)(*(int64_t*)(src + 0x10) >> 16);
        int srcBY = (int)(*(int64_t*)(src + 0x18) >> 16);
        int srcBZ = (int)(*(int64_t*)(src + 0x20) >> 16);
        int level = *(int32_t*)(src + 0x34);
        float hp  = *(float*)(src + 0xF58);

        uint32_t rng = HashSeed(zoneX, zoneY, srcBX, srcBY, srcBZ, type);
        if ((int)(RandNext(rng) % 100) >= chance) continue;

        int wantExtra = minExtra + (int)(RandNext(rng) % (uint32_t)(maxExtra - minExtra + 1));

        // Track coordinates in this cluster so nodes don't stack on top of each other.
        int placedX[kMaxClusterCap + 1];
        int placedY[kMaxClusterCap + 1];
        int placedCount = 1;
        placedX[0] = srcBX;
        placedY[0] = srcBY;

        int maxTries = wantExtra * 10;
        for (int t = 0; t < maxTries && placedCount - 1 < wantExtra && (size_t)addedInZone < room; ++t) {
            int dx = (int)(RandNext(rng) % (uint32_t)(radius * 2 + 1)) - radius;
            int dy = (int)(RandNext(rng) % (uint32_t)(radius * 2 + 1)) - radius;
            int d2 = dx * dx + dy * dy;
            if (d2 < 4 || d2 > radius * radius) continue;

            int bx = srcBX + dx;
            int by = srcBY + dy;
            if (bx < minBX || bx > maxBX || by < minBY || by > maxBY) continue;

            bool tooClose = false;
            for (int p = 0; p < placedCount; ++p) {
                int px = bx - placedX[p];
                int py = by - placedY[p];
                if (px * px + py * py < 4) { tooClose = true; break; }
            }
            if (tooClose) continue;

            int bz = srcBZ;
            bool ok = ore ? FindDepositZ(world, zone, bx, by, srcBZ, &bz)
                          : FindSurfaceZ(world, zone, bx, by, srcBZ, &bz);
            if (!ok) continue;

            uint8_t* extra = CreateResourceSpawn(bx, by, bz, hostility, type, level, hp, rng);
            if (!extra) break;

            void* val = extra;
            fn_VecPushBack(spawns, &val);
            placedX[placedCount] = bx;
            placedY[placedCount] = by;
            ++placedCount;
            ++addedInZone;
        }
    }

    if (addedInZone > 0) {
        Stats& st = GetStats();
        InterlockedIncrement(&st.clusteredZones);
        InterlockedExchangeAdd(&st.clusteredResources, addedInZone);
        Log("Mundo: zona (%d,%d) recebeu +%d recursos em clusters", zoneX, zoneY, addedInZone);
    }
}

static void __cdecl OnBeforeFinish(void* world, uint8_t* zone) {
    if (zone) ExpandResourceClusters(world, zone, *(int*)(zone + 0x60), *(int*)(zone + 0x64));
}

// lea esi,[edi+18h]; xor eax,eax; mov ecx,esi
static const unsigned char kBeforeFinishCode[] = { 0x8D, 0x77, 0x18, 0x33, 0xC0, 0x8B, 0xCE };

// Replaces the first two instructions (5 bytes) by "call thunk"; the thunk runs them at the end.
// The game jumps here from 0x5EC600 too, so the patch cannot start any earlier. Machine code
// instead of inline assembly, whose syntax differs between compilers.
static bool HookBeforeFinish() {
    uint8_t* site = (uint8_t*)Addr(kBeforeFinish);
    if (memcmp(site, kBeforeFinishCode, sizeof(kBeforeFinishCode)) != 0) return false;
    uint8_t code[] = {
        0x57,                                // push edi (zone)
        0xFF, 0xB5, 0x20, 0xED, 0xFF, 0xFF,  // push [ebp-12E0h] (world)
        0xB8, 0, 0, 0, 0,                    // mov eax, OnBeforeFinish
        0xFF, 0xD0,                          // call eax
        0x83, 0xC4, 0x08,                    // add esp, 8
        0x8D, 0x77, 0x18,                    // lea esi,[edi+18h] (replaced)
        0x33, 0xC0,                          // xor eax,eax (replaced)
        0xC3 };                              // ret
    void* target = (void*)OnBeforeFinish;
    memcpy(code + 8, &target, 4);
    uint8_t* thunk = (uint8_t*)VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!thunk) return false;
    memcpy(thunk, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), thunk, sizeof(code));

    DWORD old = 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    int32_t rel = (int32_t)(thunk - (site + 5));
    site[0] = 0xE8;
    memcpy(site + 1, &rel, 4);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return true;
}

void InstallWorldGenHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    fn_GetField      = (GetField_t)Addr(kFnGetField);
    fn_GetBlock      = (GetBlock_t)Addr(kFnGetBlock);
    fn_GameNew       = (GameNew_t)Addr(kFnGameNew);
    fn_SpawnDataCtor = (SpawnDataCtor_t)Addr(kFnSpawnDataCtor);
    fn_VecPushBack   = (VecPushBack_t)Addr(kFnVecPushBack);

    if (!HookBeforeFinish()) {
        Log("Mundo: clusters de recursos=FALHOU (exe diferente do esperado)");
        return;
    }
    Log("Mundo: clusters de recursos=ok (ativo=%d chance=%d%% extra=%d..%d raio=%d arbustos=%d minerios=%d)",
        Cfg().resourceClusters, Cfg().clusterChance, Cfg().clusterMin, Cfg().clusterMax,
        Cfg().clusterRadius, Cfg().clusterBushes, Cfg().clusterOres);
}

} // namespace cwe
