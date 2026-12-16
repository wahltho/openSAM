// Modified in the wahltho/openSAM fork on 2026-12-16:
// Verify jetway services with no generated airport guidance.
#include "check.h"
#include "ground_service_schedule.h"
struct Plane {
    bool is_helicopter_ = true;
    int calls{};
    float altitude{};
    float y_agl() { return altitude; }
    float JwStateMachine() { ++calls; return 5; }
};
struct Multiplayer {
    int updates{}, jetways{};
    float update() { ++updates; return 2; }
    float JwStateMachine() { ++jetways; return 5; }
};
struct Airport { int calls{}; float StateMachine() { ++calls; return 5; } };
struct SamAirport : Airport {
    int pending_processed{};
    float StateMachine() { ++pending_processed; return Airport::StateMachine(); }
};
int main() {
    GroundServiceSchedule schedule;
    Plane plane;
    Multiplayer multiplayer;
    SamAirport sam;
    int animations = 0;
    auto animate = [&] { ++animations; return 5.0f; };
    float delay = schedule.Tick(10, plane, &multiplayer, &sam, animate, 100);
    check(plane.calls == 0 && sam.calls == 1 && sam.pending_processed == 1,
          "helicopter skips own bridges and runs concrete SAM/DGS service");
    check(multiplayer.updates == 1 && multiplayer.jetways == 1 && animations == 1, "other services run for helicopter");
    check(delay == 2, "next callback honors multiplayer due time and avoids stale frame scheduling");
    check(schedule.Tick(11, plane, &multiplayer, &sam, animate, 100) == 1, "services not called before due");
    check(sam.calls == 1 && multiplayer.updates == 1, "due times respected");
    schedule.Tick(12, plane, &multiplayer, &sam, animate, 100);
    check(multiplayer.updates == 2, "multiplayer refresh is not delayed until DGS tick");
    plane.is_helicopter_ = false;
    schedule.Tick(15, plane, &multiplayer, &sam, animate, 100);
    check(plane.calls == 1 && sam.pending_processed == 2, "fixed wing keeps jetway and SAM extension calls");
    plane.altitude = 200;
    int updates = multiplayer.updates;
    schedule.Tick(20, plane, &multiplayer, static_cast<SamAirport*>(nullptr), animate, 100);
    check(multiplayer.updates == updates, "height gate retained");
    check(plane.calls == 2, "own jetways retain scheduling");
    GroundServiceSchedule without_guidance;
    const int before = plane.calls;
    const int animations_before = animations;
    without_guidance.Tick(0, plane, static_cast<Multiplayer*>(nullptr),
                          static_cast<Airport*>(nullptr), animate, 100);
    check(plane.calls == before + 1 && animations == animations_before + 1,
          "jetways and animations run without an airport guidance personality");
}
