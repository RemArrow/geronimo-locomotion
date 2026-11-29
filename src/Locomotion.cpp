// Locomotion - GML plugin (com.remarrow.locomotion). Walk, jog on the stick click, sprint by swinging your arms.
//
// How the game does it (BP_MovementComponent_C on BP_PlayerCharacter, disassembled from the shipped build):
//   - BeginPlay: WalkSpeed = CharacterMovement.MaxWalkSpeed (175 cm/s), JogSpeed = 2 x walk (350),
//     SprintSpeed = 1.5 x jog (525).
//   - The stick click calls OnJogButtonPressed / Released, which keep bJogButtonLeft/RightPressed.
//   - Every tick, on the locally controlled pawn only (UpdateMovementMode): no button -> walk; button and the two
//     motion controllers' WORLD speeds added up > HaulAssThreshold (150 cm/s) -> sprint; else jog. On a change
//     (UpdateMode) it sets MaxWalkSpeed locally and sends it to the server with SetMaxSpeed (a reliable server RPC
//     that sets MaxWalkSpeed there), so client prediction and the server agree.
//   - The bug: world speed includes the pawn's own movement. Once you jog at 3.5 m/s your hands move at 3.5 m/s
//     each, far past 1.5 m/s, so the click goes straight to the 5.25 m/s sprint.
//
// This plugin replaces that tick for the local player (a pre-hook on ReceiveTick that skips the blueprint's):
//   - no button -> walk (the game's own walk speed);
//   - button -> jog at JogSpeed;
//   - button + arm swing -> sprint at SprintSpeed. Arm swing = each hand's speed RELATIVE TO THE HEADSET, both in
//     tracking space (RelativeLocation of the motion controllers and the camera), so moving, turning and head bob
//     cancel out. Smoothed over ~0.3 s, with a short grace so the turn-around at each end of a swing doesn't drop
//     you back to jog.
// The speed still goes through the game's own SetMaxSpeed RPC, so the host (with or without this plugin) moves
// you at the same speed your client predicts. Only the local player's own machine decides; nothing else changes.
//
// Settings: GML\config\com.remarrow.locomotion.cfg.
#define NOMINMAX
#include <GML/GML.hpp>
#include <windows.h>
#include <algorithm>
#include <cmath>

using namespace gml;

#define LOCO_VERSION "0.1.0"
GML_PLUGIN("com.remarrow.locomotion", "Locomotion", LOCO_VERSION);

struct Vec { double x, y, z; };
static Vec Sub(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static double Len(Vec a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

// ------------------------------------------------------------------ settings

static bool s_enabled = true, s_requireSwing = true, s_bothHands = true, s_debug = false;
static double s_jog = 300, s_sprint = 450;       // cm/s
static double s_threshold = 60;                  // cm/s, smoothed hand speed relative to the head
static double s_grace = 0.5, s_sprintAfter = 2.5; // seconds

// ------------------------------------------------------------------ per-pawn state (only the local pawn is driven)

enum Mode : uint8_t { Walk = 0, Jog = 1, Sprint = 2 };  // the game's EPlayerMovementMode

struct State {
    GUObject* comp = nullptr;
    bool havePrev = false;
    Vec prevL{}, prevR{};
    double swingL = 0, swingR = 0;  // smoothed cm/s
    bool sprinting = false;
    double belowFor = 0;            // seconds the swing has been under the release level
    double jogFor = 0;              // seconds jogging while moving (RequireArmSwing = false)
    double lastSent = -1;           // last speed sent with SetMaxSpeed
    Mode mode = Walk;
    double logIn = 0;
};
static State s_st;

static bool CallBool(Object o, const char* fn) { Params p(o, fn); p.Call(); return p.Return<bool>(); }
static Vec RelLoc(Object c) { return c ? c.Get<Vec>("RelativeLocation") : Vec{}; }
static const char* ModeName(Mode m) { return m == Walk ? "walk" : m == Jog ? "jog" : "sprint"; }

// Returns true when it drove the pawn (the blueprint's own tick is then skipped).
static bool Drive(Object comp, float dt) {
    Object ch = comp.GetObj("Character");
    if (!ch || !CallBool(ch, "IsLocallyControlled")) return false;
    Object cmc = ch.GetObj("CharacterMovement");
    if (!cmc) return false;
    if (s_st.comp != comp.ptr) {
        s_st = State{};
        s_st.comp = comp.ptr;
        Log("driving {} (game walk {:.0f} cm/s; jog {:.0f}, sprint {:.0f})", ch.Name(), comp.Get<double>("WalkSpeed"), s_jog, s_sprint);
    }
    State& st = s_st;
    if (dt <= 0 || dt > 0.25f) dt = 1.0f / 60;

    double walk = comp.Get<double>("WalkSpeed");
    if (walk <= 0) walk = 175;
    double jog = std::max(s_jog, walk), sprint = std::max(s_sprint, jog);
    // The game's own press handler (SetJogging) uses these straight away; keep them ours.
    comp.Set<double>("JogSpeed", jog);
    comp.Set<double>("SprintSpeed", sprint);

    // Arm swing: hands relative to the headset, all in the VR origin's space.
    Object cam = ch.GetObj("VRReplicatedCamera");
    Vec head = RelLoc(cam);
    Vec l = Sub(RelLoc(ch.GetObj("LeftMotionController")), head);
    Vec r = Sub(RelLoc(ch.GetObj("RightMotionController")), head);
    if (st.havePrev) {
        double vl = Len(Sub(l, st.prevL)) / dt, vr = Len(Sub(r, st.prevR)) / dt;
        if (vl > 2000) vl = 0;  // tracking jumps (lost tracking, recentre) are not swings
        if (vr > 2000) vr = 0;
        double a = 1 - std::exp(-dt / 0.3);
        st.swingL += (vl - st.swingL) * a;
        st.swingR += (vr - st.swingR) * a;
    }
    st.prevL = l;
    st.prevR = r;
    st.havePrev = true;
    double swing = s_bothHands ? (st.swingL + st.swingR) / 2 : std::max(st.swingL, st.swingR);

    bool button = comp.GetBool("bJogButtonLeftPressed") || comp.GetBool("bJogButtonRightPressed");
    Params gv(ch, "GetVelocity");
    gv.Call();
    Vec vel = gv.Return<Vec>();
    bool moving = std::sqrt(vel.x * vel.x + vel.y * vel.y) > walk * 0.5;

    if (!button) {
        st.sprinting = false;
        st.belowFor = st.jogFor = 0;
    } else {
        st.jogFor = moving ? st.jogFor + dt : 0;
        if (swing >= s_threshold) {
            st.sprinting = true;
            st.belowFor = 0;
        } else if (st.sprinting && swing < s_threshold * 0.6) {
            st.belowFor += dt;
        } else {
            st.belowFor = 0;
        }
        bool timed = !s_requireSwing && st.jogFor >= s_sprintAfter;
        if (timed) st.sprinting = true;
        else if (st.sprinting && (st.belowFor >= s_grace || !moving && s_requireSwing && st.belowFor > 0)) st.sprinting = false;
        if (!s_requireSwing && !moving) st.sprinting = false;
    }
    Mode mode = !button ? Walk : st.sprinting ? Sprint : Jog;
    double speed = mode == Walk ? walk : mode == Jog ? jog : sprint;

    comp.Set<uint8_t>("Mode", (uint8_t)mode);
    if (std::fabs(cmc.Get<float>("MaxWalkSpeed") - speed) > 0.5) cmc.Set<float>("MaxWalkSpeed", (float)speed);
    if (std::fabs(st.lastSent - speed) > 0.5) {
        // Reliable server RPC (the game's own); on the host or offline it runs right here.
        Params p(comp, "SetMaxSpeed");
        p.Set("Value", speed).Call();
        st.lastSent = speed;
    }
    if (s_debug && mode != st.mode) Log("{} -> {} ({:.0f} cm/s, swing {:.0f} cm/s)", ModeName(st.mode), ModeName(mode), speed, swing);
    st.mode = mode;
    if (s_debug && button && (st.logIn -= dt) <= 0) {
        st.logIn = 1;
        Log("swing L {:.0f} R {:.0f} -> {:.0f} cm/s (threshold {:.0f}), {}, moving {:.0f} cm/s",
            st.swingL, st.swingR, swing, s_threshold, ModeName(mode), std::sqrt(vel.x * vel.x + vel.y * vel.y));
    }
    return true;
}

GML_AWAKE() {
    s_enabled = Config.Bind("General", "Enabled", true, "Use this plugin's walk / jog / sprint. false = the game's own.").Value();
    s_debug = Config.Bind("General", "DebugLog", false, "Log the arm-swing speed every second while the stick is clicked, and every walk/jog/sprint change (GML\\LogOutput.log). For tuning the threshold.").Value();
    s_jog = std::clamp(Config.Bind("Speeds", "JogSpeed", 3.0f, "Metres per second while the stick is clicked. The game walks at 1.75; its own jog was 3.5.").Value(), 0.5f, 15.0f) * 100.0;
    s_sprint = std::clamp(Config.Bind("Speeds", "SprintSpeed", 4.5f, "Metres per second when you also swing your arms. The game's own sprint was 5.25.").Value(), 0.5f, 15.0f) * 100.0;
    s_requireSwing = Config.Bind("ArmSwing", "RequireArmSwing", true, "true: sprint only while you swing your arms. false: swinging still sprints, and so does jogging for SprintAfterSeconds.").Value();
    s_threshold = std::clamp(Config.Bind("ArmSwing", "Threshold", 0.6f, "How fast your hands must move relative to your headset to sprint, in metres per second (smoothed over about 0.3 s). Lower = easier to trigger.").Value(), 0.1f, 5.0f) * 100.0;
    s_bothHands = Config.Bind("ArmSwing", "BothHands", true, "true: the average of both hands counts (swing both). false: the faster hand counts (one hand can hold a gun).").Value();
    s_grace = std::clamp(Config.Bind("ArmSwing", "StopAfterSeconds", 0.5f, "Keep sprinting this long after the swing slows down, so the end of each swing doesn't drop you to jog.").Value(), 0.0f, 5.0f);
    s_sprintAfter = std::clamp(Config.Bind("ArmSwing", "SprintAfterSeconds", 2.5f, "With RequireArmSwing = false: seconds of jogging before you sprint without swinging.").Value(), 0.0f, 60.0f);

    if (!s_enabled) {
        Log("Locomotion {} disabled in its config - the game's own movement is used", LOCO_VERSION);
        return 0;
    }
    int h = Hook("BP_MovementComponent_C:ReceiveTick", [](Object self, GUFunction* fn, void* params) {
        return Drive(self, Param<float>(fn, params, "DeltaSeconds"));
    });
    Log("Locomotion {}: jog {:.2f} m/s, sprint {:.2f} m/s, arm swing {} (threshold {:.2f} m/s, {}){}", LOCO_VERSION,
        s_jog / 100, s_sprint / 100, s_requireSwing ? "required" : "or time", s_threshold / 100,
        s_bothHands ? "both hands" : "faster hand", h ? "" : " - HOOK FAILED");
    return 0;
}
