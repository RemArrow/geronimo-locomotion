// LocomotionDev - in-game test harness for the Locomotion plugin. Not shipped; never left installed.
// Loads TrainingGrounds flat (-nohmd), then with Locomotion installed alongside:
//   walk forward              -> expect MaxWalkSpeed = the game's walk (175)
//   click (OnJogButtonPressed) -> expect jog (JogSpeed)
//   + fake arm swing (motion controllers moved in a sine, opposite phase) -> expect sprint (SprintSpeed)
//   swing stops, still clicked -> expect jog again after the grace time
//   release                   -> expect walk
// Each stage logs "STAGE <name>: MaxWalkSpeed X, ground speed Y, mode Z". Ends with "DEV TEST COMPLETE".
#define NOMINMAX
#include <GML/GML.hpp>
#include <windows.h>
#include <cmath>

using namespace gml;

GML_PLUGIN("com.remarrow.locomotiondev", "LocomotionDev", "0.1.0");

struct Vec { double x, y, z; };
static const char* kMap = "/Game/Maps/Training/TrainingGrounds";

static Object Pawn() {
    Params p(Lib("GameplayStatics"), "GetPlayerPawn");
    p.SetObj("WorldContextObject", Object(API->WorldContext())).Set("PlayerIndex", (int32_t)0).Call();
    return p.Return<GUObject*>();
}

static int s_step = -1;
static double s_wait = 0, s_t = 0;
static bool s_swing = false, s_walking = false;
static Vec s_l0{}, s_r0{}, s_start{}, s_dir{1, 0, 0};

static Vec Loc(Object a) { Params p(a, "K2_GetActorLocation"); p.Call(); return p.Return<Vec>(); }
// Free distance along a direction from the start, at waist height (Visibility trace, up to 20 m).
static double Free(Object pawn, Vec d) {
    Vec a = s_start, b = {a.x + d.x * 2000, a.y + d.y * 2000, a.z};
    Params t(Lib("KismetSystemLibrary"), "LineTraceSingle");
    t.SetObj("WorldContextObject", Object(API->WorldContext())).Set("Start", a).Set("End", b).Set("bIgnoreSelf", true).Call();
    if (!t.Return<bool>()) return 2000;
    GML_PropInfo i{};
    // FHitResult.Distance (float) - read by name from the struct.
    GFProperty* hp = API->FindProperty((GUStruct*)API->FindFunction(Lib("KismetSystemLibrary").Struct(), "LineTraceSingle"), "OutHit");
    API->GetPropertyInfo(hp, &i);
    GFProperty* dp = i.structType ? API->FindProperty(i.structType, "Distance") : nullptr;
    GML_PropInfo di{};
    if (!dp || !API->GetPropertyInfo(dp, &di)) return 0;
    float dist = 0;
    std::memcpy(&dist, (uint8_t*)t.Ptr("OutHit") + di.offset, 4);
    return dist;
}
static void Reset(Object pawn) {  // back to the start, facing the clear direction
    Params p(pawn, "K2_SetActorLocation");
    p.Set("NewLocation", s_start).Set("bTeleport", true).Call();
}

static void Report(const char* name) {
    Object pawn = Pawn();
    Object comp = pawn ? pawn.GetObj("BP_JoggingComponent") : Object();
    Object cmc = pawn ? pawn.GetObj("CharacterMovement") : Object();
    Params gv(pawn, "GetVelocity");
    gv.Call();
    Vec v = gv.Return<Vec>();
    Log("STAGE {}: MaxWalkSpeed {:.0f}, ground speed {:.0f}, mode {}, jog button {}", name, cmc ? cmc.Get<float>("MaxWalkSpeed") : -1.0f,
        std::sqrt(v.x * v.x + v.y * v.y), comp ? (int)comp.Get<uint8_t>("Mode") : -1, comp ? comp.GetBool("bJogButtonLeftPressed") : false);
}

static void Press(bool down) {
    Object comp = Pawn().GetObj("BP_JoggingComponent");
    Params p(comp, down ? "OnJogButtonPressed" : "OnJogButtonReleased");
    p.Set("bIsLeftController", true).Call();
}

static void Step() {
    Object pawn = Pawn();
    switch (s_step) {
    case 0: {
        Object comp = pawn ? pawn.GetObj("BP_JoggingComponent") : Object();
        Log("pawn {} comp {} walk {:.0f} jog {:.0f} sprint {:.0f}", pawn.Name(), comp.Name(), comp.Get<double>("WalkSpeed"),
            comp.Get<double>("JogSpeed"), comp.Get<double>("SprintSpeed"));
        s_l0 = pawn.GetObj("LeftMotionController").Get<Vec>("RelativeLocation");
        s_r0 = pawn.GetObj("RightMotionController").Get<Vec>("RelativeLocation");
        s_start = Loc(pawn);
        double best = -1;
        for (int k = 0; k < 16; k++) {
            double a = k * 3.14159265 / 8;
            Vec d = {std::cos(a), std::sin(a), 0};
            double f = Free(pawn, d);
            if (f > best) { best = f; s_dir = d; }
        }
        Log("clear direction ({:.2f}, {:.2f}): {:.0f} cm free", s_dir.x, s_dir.y, best);
        Report("idle");
        s_walking = true;
        s_wait = 2.0;
        break;
    }
    case 1: Report("walk"); Reset(pawn); Press(true); s_wait = 2.0; break;
    case 2: Report("jog"); Reset(pawn); s_swing = true; s_wait = 2.0; break;
    case 3: Report("jog+swing"); Reset(pawn); s_swing = false; s_wait = 2.0; break;
    case 4: Report("swing stopped"); Reset(pawn); Press(false); s_wait = 2.0; break;
    case 5: Report("released"); s_walking = false; s_wait = 1; break;
    default: Log("DEV TEST COMPLETE"); s_step = 99; return;
    }
    s_step++;
}

GML_AWAKE() {
    On(GML_EVENT_WORLD_BEGIN_PLAY, [](void* gm) {
        std::string level = Object((GUObject*)gm).Path();
        if (level.find("/Game/Maps/MainMenu/") == 0) {
            Params p(Lib("GameplayStatics"), "OpenLevel");
            p.SetObj("WorldContextObject", Object(API->WorldContext())).Set("LevelName", API->MakeName(kMap)).Set("bAbsolute", true).Call();
        } else if (level.find(kMap) == 0) {
            s_step = 0;
            s_wait = 8;
        }
    });
    On(GML_EVENT_TICK, [](void*) {
        static LARGE_INTEGER freq{}, last{};
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); last = now; }
        double dt = double(now.QuadPart - last.QuadPart) / double(freq.QuadPart);
        last = now;
        if (s_step < 0 || s_step >= 99) return;
        s_t += dt;
        Object pawn = Pawn();
        if (!pawn) return;
        if (s_walking) {
            Params m(pawn, "AddMovementInput");
            m.Set("WorldDirection", s_dir).Set("ScaleValue", 1.0f).Set("bForce", true).Call();
        }
        if (s_swing) {  // 25 cm swings at 1.5 Hz, hands opposite
            double s = 25 * std::sin(s_t * 2 * 3.14159265 * 1.5);
            Vec l = {s_l0.x + s, s_l0.y, s_l0.z + s * 0.4}, r = {s_r0.x - s, s_r0.y, s_r0.z - s * 0.4};
            Params pl(pawn.GetObj("LeftMotionController"), "K2_SetRelativeLocation");
            pl.Set("NewLocation", l).Call();
            Params pr(pawn.GetObj("RightMotionController"), "K2_SetRelativeLocation");
            pr.Set("NewLocation", r).Call();
        }
        if ((s_wait -= dt) <= 0) Step();
    });
    return 0;
}
