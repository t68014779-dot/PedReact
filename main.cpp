// PedReact - reaccion de peds a golpes melee (tambaleo aleatorio) y disparos
// AML 32 bits (armeabi-v7a), libGTASA.so 2.00
// ATENCION: todo lo marcado con [VERIFICAR] no esta probado.
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <unordered_map>
#include <cstdlib>
#include <cmath>
#include <ctime>

MYMODCFG(net.user.pedreact, PedReact, 1.0, Tu Nombre)

// ===================== AJUSTES =====================
static const int   MIN_HITS         = 2;     // golpes minimos para tambalear
static const int   MAX_HITS         = 4;     // golpes maximos
static const float RESET_SECONDS    = 4.0f;  // sin pegarle X seg -> reinicia contador

static const float STAGGER_FORCE    = 0.06f; // empujon del tambaleo (melee)
static const float DEATH_FORCE_MELEE= 0.18f; // si muere por melee
static const float SHOT_FORCE_HEAD  = 0.10f;
static const float SHOT_FORCE_TORSO = 0.06f;
static const float SHOT_FORCE_LIMBS = 0.04f;
static const float DEATH_FORCE_SHOT = 0.22f; // si muere por disparo
static const float UP_BOOST         = 0.02f; // empujon hacia arriba
// ===================================================

// [VERIFICAR] offsets (layout tipo PC/Android 2.00)
#define OFF_MATRIX_PTR   0x14   // CPlaceable::m_matrix
#define OFF_MATRIX_POS   0x30   // CMatrix: posicion XYZ
#define OFF_MOVESPEED    0x48   // CPhysical::m_vecMoveSpeed
#define OFF_HEALTH       0x540  // CPed::m_fHealth

// CPedDamageResponseCalculator [VERIFICAR]
struct DmgCalc {
    void*  damager;     // +0  CEntity*
    float  factor;      // +4
    int    pieceType;   // +8  (9 = cabeza, 3 = torso)
    int    weaponType;  // +12
    bool   speak;       // +16
};

typedef void (*ComputeFn)(DmgCalc*, void* ped, void* response, bool);
static ComputeFn Orig = nullptr;

struct PedState { int hits; int threshold; double lastHit; };
static std::unordered_map<void*, PedState> g_state;

static double Now() {
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static int RandRange(int a, int b) { return a + rand() % (b - a + 1); }

static bool GetPos(void* ent, float* out) {
    if (!ent) return false;
    char* m = *(char**)((char*)ent + OFF_MATRIX_PTR);
    if (!m) return false;
    float* p = (float*)(m + OFF_MATRIX_POS);
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
    return true;
}

static void Push(void* ped, const float* dir, float force) {
    float* spd = (float*)((char*)ped + OFF_MOVESPEED);
    spd[0] += dir[0] * force;
    spd[1] += dir[1] * force;
    spd[2] += UP_BOOST;
}

static bool IsMelee(int w) { return (w >= 0 && w <= 9) || w == 15; }
static bool IsBullet(int w) { return (w >= 22 && w <= 34) || w == 38; }

static void Hooked(DmgCalc* calc, void* ped, void* response, bool b)
{
    // guardamos datos ANTES de que el juego los procese
    int weapon = calc->weaponType;
    int piece  = calc->pieceType;
    void* damager = calc->damager;

    Orig(calc, ped, response, b);

    if (!ped) return;
    bool melee = IsMelee(weapon), bullet = IsBullet(weapon);
    if (!melee && !bullet) return;

    // direccion tirador -> ped
    float pp[3], dp[3], dir[2] = {0, 0};
    if (!GetPos(ped, pp)) return;
    if (GetPos(damager, dp)) {
        dir[0] = pp[0] - dp[0];
        dir[1] = pp[1] - dp[1];
        float len = sqrtf(dir[0]*dir[0] + dir[1]*dir[1]);
        if (len < 0.001f) return;
        dir[0] /= len; dir[1] /= len;
    } else return;

    bool dead = *(float*)((char*)ped + OFF_HEALTH) <= 0.0f;

    if (bullet) {
        float f = SHOT_FORCE_LIMBS;
        if (piece == 9) f = SHOT_FORCE_HEAD;
        else if (piece == 3) f = SHOT_FORCE_TORSO;
        if (dead) f = DEATH_FORCE_SHOT;
        Push(ped, dir, f);
        return;
    }

    // MELEE: contador aleatorio por ped
    if (dead) { Push(ped, dir, DEATH_FORCE_MELEE); g_state.erase(ped); return; }

    double now = Now();
    PedState& s = g_state[ped];
    if (s.hits == 0 || now - s.lastHit > RESET_SECONDS) {
        s.hits = 0;
        s.threshold = RandRange(MIN_HITS, MAX_HITS);
    }
    s.hits++;
    s.lastHit = now;

    if (s.hits >= s.threshold) {
        Push(ped, dir, STAGGER_FORCE);        // tambaleo
        s.hits = 0;                           // nuevo sorteo en el proximo golpe
    }

    if (g_state.size() > 256) g_state.clear(); // evita crecer sin limite
}

extern "C" void OnModLoad()
{
    srand((unsigned)time(nullptr));
    void* hGTASA = aml->GetLibHandle("libGTASA.so");
    if (!hGTASA) { logger->Error("PedReact: no se encontro libGTASA.so"); return; }

    // [VERIFICAR] simbolo exacto
    void* target = (void*)aml->GetSym(hGTASA,
        "_ZN25CPedDamageResponseCalculator21ComputeDamageResponseEP4CPedR18CPedDamageResponseb");
    if (!target) { logger->Error("PedReact: simbolo ComputeDamageResponse NO encontrado"); return; }

    aml->Hook(target, (void*)Hooked, (void**)&Orig);
    logger->Info("PedReact: hook instalado");
}
