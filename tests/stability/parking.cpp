// Created in the wahltho/openSAM fork on 2026-12-26, LGPL-2.1-or-later.
// Real airport state machine and marshaller, with SDK/aircraft/OFP doubles.
#include "check.h"
#include "dgs/airport.h"
#include "dgs/plane.h"
#include "ground_phase.h"
#include "simbrief.h"
#include <unordered_set>

void LogMsgImpl(const std::string&) noexcept {}
float now = 200;
unsigned int ref_gen = 1;
void CheckRefFrameShift() {}
static double px, pz, frame_x, frame_z;
static float heading, brake = 1;
static bool beacon = true, engines = true;
static int chocks, connected, created, pax = 100;
static std::unordered_set<XPLMInstanceRef> instances;
XPLMDataRef plane_x_dr = reinterpret_cast<XPLMDataRef>(1);
XPLMDataRef plane_z_dr = reinterpret_cast<XPLMDataRef>(2);
XPLMDataRef plane_true_psi_dr = reinterpret_cast<XPLMDataRef>(3);
XPLMDataRef parkbrake_dr = reinterpret_cast<XPLMDataRef>(4);
XPLMDataRef sin_wave_dr = reinterpret_cast<XPLMDataRef>(5);
XPLMProbeRef probe_ref;
XPLMProbeInfo_t probeinfo;
Ofp Ofp::ofp;
bool Ofp::LoadIfNewer() { return false; }
namespace dgs {
std::shared_ptr<Plane> plane;
int ObjInstance::active_instances_ = 0;
const char* dgs_dlist_dr[] = {"opensam/dgs/status", nullptr};
DGS::~DGS() = default;
bool Plane::BeaconOn() { return beacon; }  // already debounced at this boundary
bool Plane::EnginesOn() { return engines; }
int Plane::PaxNo() { return pax; }
bool Plane::SetChocks() { ++chocks; return true; }
}
extern "C" {
float XPLMGetDataf(XPLMDataRef dr) {
    if (dr == plane_true_psi_dr) return heading;
    if (dr == parkbrake_dr) return brake;
    if (dr == plane_x_dr) return static_cast<float>(px);
    if (dr == plane_z_dr) return static_cast<float>(pz);
    return 0;
}
double XPLMGetDatad(XPLMDataRef dr) { return dr == plane_x_dr ? px : pz; }
void XPLMWorldToLocal(double lat, double lon, double alt, double* x, double* y, double* z) {
    *x = lon + frame_x; *y = alt; *z = -lat + frame_z;
}
void XPLMLocalToWorld(double x, double y, double z, double* lat, double* lon, double* alt) {
    *lat = -(z - frame_z); *lon = x - frame_x; *alt = y;
}
XPLMProbeResult XPLMProbeTerrainXYZ(XPLMProbeRef, float x, float, float z, XPLMProbeInfo_t* p) {
    p->locationX = x; p->locationY = 0; p->locationZ = z; p->is_wet = 0;
    return xplm_ProbeHitTerrain;
}
XPLMObjectRef XPLMLoadObject(const char*) { return reinterpret_cast<XPLMObjectRef>(1); }
XPLMInstanceRef XPLMCreateInstance(XPLMObjectRef, const char**) {
    auto handle = reinterpret_cast<XPLMInstanceRef>(new int(++created));
    instances.insert(handle); return handle;
}
void XPLMDestroyInstance(XPLMInstanceRef handle) {
    check(instances.erase(handle) == 1, "actual instance removed exactly once");
    delete reinterpret_cast<int*>(handle);
}
void XPLMInstanceSetPositionDouble(XPLMInstanceRef handle, const XPLMDrawInfoDouble_t*, const float*) {
    check(instances.contains(handle), "marshaller updates a live instance");
}
}

struct Plane : dgs::Plane {
    dgs::EqStatusVal GetPbbEqStatus() override { return dgs::kEqUnknown; }
    Plane() { nw_z_ = mw_z_ = 0; }
};
struct Display : dgs::DGS {
    dgs::Mode mode = dgs::kIdle;
    bool HasEqStatus() const noexcept override { return true; }
    bool isVdgs() const noexcept override { return true; }
    void SetMode(dgs::Mode value) override { mode = value; }
    void SetGuidanceParams(const dgs::GuidanceParams&) override {}
    void SetPos(const XPLMDrawInfoDouble_t&, float) override {}
    void SetPos(const XPLMDrawInfoDouble_t&) override {}
    void UpdateInstance() override {}
};
struct Stand : dgs::Stand {
    Stand(const dgs::AptStand& as, const std::string& id, bool vdgs) : dgs::Stand(as, id, 0) {
        if (vdgs) dgs_ = std::make_unique<Display>();
        else dgs_ = dgs::CreateMarshaller(as.name);
        SetDgsPosition(as.lat, as.lon, 0, as.lon + frame_x, 0, -as.lat + frame_z, as.hdgt);
        dgs_->SetPos(drawinfo_, 0);
    }
    bool has_jw() const override { return true; }
    dgs::Mode display_mode() const { return dynamic_cast<Display*>(dgs_.get())->mode; }
};
struct Airport : dgs::Airport {
    bool external = false;
    explicit Airport(const dgs::AptAirport& apt, bool vdgs) : dgs::Airport(apt) {
        for (const auto& as : apt.stands_) stands_.push_back(std::make_unique<Stand>(as, name_, vdgs));
    }
    bool auto_post_parkbrake() const override { return true; }
    void ConnectJetway() override { ++connected; }
    bool UsesExternalGuidance(dgs::Stand&) override { return external; }
    bool anchored() const { return parked_position_valid_; }
    void CompletionMode(State state) { state_ = state; state_change_ts_ = now; }
    dgs::Mode display_mode() const { return static_cast<Stand&>(*stands_[0]).display_mode(); }
};
struct Fixture {
    dgs::AptAirport apt{"EYVI"};
    std::unique_ptr<Airport> airport;
    bool vdgs;
    explicit Fixture(bool display = false) : vdgs(display) {
        check(instances.empty(), "preceding fixture retired its marshallers");
        px = pz = frame_x = frame_z = 0; heading = 0; brake = 1;
        beacon = engines = true; chocks = connected = created = 0; pax = 100; now += 100;
        dgs::plane = std::make_shared<Plane>();
        apt.stands_.push_back({"Stand 212", 0, 0, 0});
        apt.stands_.push_back({"Neighbor", 0, 10, 0}); // ten metres forward
        airport = std::make_unique<Airport>(apt, vdgs);
    }
    void Tick(float dt = 0.3f) { now += dt; airport->StateMachine(); }
    void Park(float lateral = 0) {
        px = lateral;
        airport->SetArrival();
        for (int tick = 0; tick < 4; ++tick) Tick();
        check(airport->state() == Airport::kParkBrakeSet && airport->active_stand() == 0,
              "real arrival reaches parking confirmation at first stand");
        check(instances.size() == (vdgs ? 0u : 1u) && airport->anchored(), "guidance active and parking anchor captured");
    }
    ~Fixture() { airport.reset(); dgs::plane.reset(); check(instances.empty(), "fixture leaves no SDK instances"); }
};

int main() {
    check(dgs::InitMarshaller("synthetic/"), "SDK-double marshaller objects initialized");
    {
        Fixture f;
        GroundPhase phase;
        phase.Update(now, true);
        check(phase.event() == GroundPhase::Event::InitialGround, "EYVI loaded departure is initial ground");
        f.airport->Activate(false); // production host's InitialGround activation
        for (int tick = 0; tick < 10; ++tick) { pz -= 5; f.Tick(3); }
        check(f.airport->state() == Airport::kIdle && f.airport->active_stand() == -1 && created == 0,
              "hot-start departure and passing stands never instantiate arrival marshallers");
        check(connected == 0 && chocks == 0, "loaded departure cannot perform arrival ground services");
    }
    {
        Fixture f; f.Park();
        f.airport->Activate(false);
        check(f.airport->state() == Airport::kIdle && instances.empty() && !f.airport->anchored(),
              "same-ICAO initial activation retires old arrival and clears parking anchor");
        f.airport->SetArrival();
        f.Tick(3); f.Tick(); f.Tick(); f.Tick(); // preserve the existing two-second stand-search throttle
        check(instances.size() == 1, "explicit arrival activation remains available after suppression");
    }
    for (auto state : {Airport::kParkBrakeSet, Airport::kBeaconOff, Airport::kDone,
                       Airport::kParked, Airport::kDeboarding}) {
        for (auto movement : {std::pair{0.0, -11.0}, std::pair{0.0, 3.0}, std::pair{3.0, 0.0}}) {
            Fixture f; f.Park();
            f.airport->CompletionMode(state);
            brake = 0; px = movement.first; pz = movement.second;
            f.Tick(3);
            check(f.airport->state() == Airport::kIdle && f.airport->active_stand() == -1 && instances.empty(),
                  "movement after parking immediately retires guidance before neighbor selection");
            check(created == 1 && connected == 0 && chocks == 0,
                  "aborted parking cannot create a neighbor marshaller or perform docking/chocks");
            f.Tick(6);
            check(created == 1 && f.airport->state() == Airport::kIdle, "continued taxi cannot rearm arrival");
        }
    }
    {
        Fixture f; f.Park(1.9f);
        px = 2.1; pz = 0.1; f.Tick(3);
        check(f.airport->state() == Airport::kParkBrakeSet && f.airport->active_stand() == 0,
              "jitter around accepted lateral stop does not use a radius around ideal stand center");
        frame_x = 10000; frame_z = -30000; px += frame_x; pz += frame_z; ++ref_gen;
        f.Tick(3);
        check(f.airport->state() == Airport::kParkBrakeSet && instances.size() == 1,
              "reference-frame shift preserves the stand-relative parking anchor");
        px += 2.1; f.Tick();
        check(f.airport->state() == Airport::kIdle && instances.empty(), "actual movement after frame shift still aborts");
    }
    {
        Fixture f; f.Park(); px = 2; f.Tick();
        check(f.airport->state() == Airport::kParkBrakeSet, "exact two-metre displacement remains inside margin");
        px = 2.01; f.Tick();
        check(f.airport->state() == Airport::kIdle, "displacement beyond the margin ends parking guidance");
    }
    {
        Fixture f;
        dgs::plane->nw_z_ = 5; dgs::plane->mw_z_ = -2; heading = 5;
        px = 1.9; pz = 5;
        f.airport->SetSelectedStand(0); f.airport->SetArrival();
        for (int tick = 0; tick < 4; ++tick) f.Tick();
        check(f.airport->state() == Airport::kParkBrakeSet && f.airport->anchored(),
              "accepted angled parking with nonzero wheel offsets captures actual plane position");
        px += 0.1; f.Tick();
        check(f.airport->state() == Airport::kParkBrakeSet,
              "bugwheel outside ideal radius cannot invalidate an accepted main-wheel stop");
    }
    {
        Fixture f; f.airport->SetSelectedStand(0); f.Park();
        pz = -11; f.Tick(3);
        check(f.airport->selected_stand() == -1 && f.airport->active_stand() == -1,
              "manual stand selection cannot keep stale guidance alive after movement");
    }
    {
        Fixture f; f.Park(); beacon = false;
        f.Tick();
        check(f.airport->state() == Airport::kBeaconOff, "normal parking waits for beacon off");
        f.Tick(5.1f);
        check(f.airport->state() == Airport::kDone && connected == 1 && chocks == 1,
              "stationary parking preserves existing automatic ground service behavior");
        f.Tick(4);
        check(instances.size() == 1, "normal final cleanup delay retained");
        f.Tick(1.1f);
        check(f.airport->state() == Airport::kIdle && instances.empty(), "normal parked marshaller cleanup retained");
    }
    {
        Fixture f; f.Park(); beacon = false; f.Tick(); pz = 3; f.Tick(6);
        check(connected == 0 && chocks == 0 && instances.empty(),
              "moving during beacon-off settling cannot execute stale ground service actions");
    }
    {
        Fixture f; pz = 20; f.airport->SetArrival();
        f.Tick(); f.Tick(); beacon = false; f.Tick();
        check(f.airport->state() == Airport::kDone && !f.airport->anchored(),
              "unfinished arrival can complete without a parking anchor");
        pz = -10; f.Tick(3);
        check(f.airport->state() == Airport::kDone && f.airport->active_stand() == 0,
              "DONE never captures a neighbor even without a parking anchor");
        f.Tick(3);
        check(f.airport->state() == Airport::kIdle && instances.empty() && connected == 0 && chocks == 0,
              "unfinished arrival completes existing cleanup without ground service actions");
    }
    {
        Fixture f(true); beacon = engines = false; pax = 0;
        f.airport->Activate(false); f.Tick(3);
        check(f.airport->state() == Airport::kDeparture && f.airport->display_mode() == dgs::kDeparture,
              "normal VDGS departure display remains available when starting cold at the stand");
        beacon = engines = true; f.Tick(3);
        check(f.airport->state() == Airport::kIdle && f.airport->display_mode() == dgs::kIdle,
              "VDGS departure display still idles on beacon or engine start");
    }
    {
        Fixture f(true); f.Park(); pz = 3; f.Tick(3);
        check(f.airport->state() == Airport::kIdle && f.airport->display_mode() == dgs::kIdle &&
              connected == 0 && chocks == 0,
              "moving away ends VDGS arrival as well without stale service actions");
    }
    {
        Fixture f; f.airport->external = true; f.airport->SetArrival();
        f.Tick(); f.Tick();
        check(instances.empty() && connected == 0 && chocks == 0,
              "external AutoGate guidance ownership still suppresses only generated guidance");
        f.airport->external = false;
        f.Tick(); f.Tick(); f.Tick(); f.Tick();
        check(instances.size() == 1, "native arrival can resume after the external claim disappears");
    }
    {
        Fixture f; f.Park(); f.airport->external = true; f.Tick();
        check(f.airport->state() == Airport::kEngaged && f.airport->anchored() && instances.empty(),
              "late external guidance claim retires native instance but preserves accepted parking anchor");
        f.airport->external = false; pz = -11; f.Tick(3);
        check(f.airport->state() == Airport::kIdle && f.airport->active_stand() == -1 && instances.empty(),
              "movement after late external claim ends guidance before neighbor selection");
        f.Tick(6);
        check(created == 1 && connected == 0 && chocks == 0 && f.airport->state() == Airport::kIdle,
              "lost external claim cannot rearm arrival after leaving accepted parking");
    }
    {
        Fixture f;
        GroundPhase phase; phase.Update(now, false); phase.Update(now + 1, true);
        check(phase.event() == GroundPhase::Event::Landed, "loaded airborne flight can land after one second");
        f.airport->Activate(true); f.Tick();
        check(f.airport->state() == Airport::kTrack, "observed landing still arms real arrival guidance");
    }
}
