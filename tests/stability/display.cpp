#include "check.h"
#include "temp_dir.h"
#include "dgs/dyn_display.h"
#include <thread>
#include <chrono>
#include <vector>
std::string xp_dir, tmp_dir;
static const auto main_thread = std::this_thread::get_id();
static int errors{}, loads{};
void LogMsgImpl(const std::string& line) noexcept {
    check(std::this_thread::get_id() == main_thread, "SDK logging stays on main thread");
    if (line.find("could not") != std::string::npos) ++errors;
}
extern "C" {
void XPLMUnloadObject(XPLMObjectRef) {
    check(std::this_thread::get_id() == main_thread, "unload stays on main thread");
}
void XPLMLoadObjectAsync(const char*, XPLMObjectLoaded_f callback, void* ref) {
    check(std::this_thread::get_id() == main_thread, "load stays on main thread");
    ++loads;
    callback(reinterpret_cast<XPLMObjectRef>(1), ref);
}
}
template <class Predicate> static void wait_for(Predicate ready) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!ready()) {
        check(std::chrono::steady_clock::now() < deadline, "background work completes within timeout");
        dgs::DynDisplay::Display::BgPostProcess();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
int main() {
    using namespace dgs::DynDisplay;
    TempDir temp;
    xp_dir = temp.path.string() + "/";
    tmp_dir = "missing/";
    auto failed = Display::Create(1, 1, 0, 0, 0);
    failed->Bake();
    wait_for([] { return errors == 1; });
    check(!failed->GetXplmObj() && loads == 0, "OBJ failure does not load broken object or terminate worker");
    failed.reset();
    tmp_dir.clear();
    auto good = Display::Create(1, 1, 0, 0, 0);
    good->Bake();
    wait_for([&] { return good->GetXplmObj() != nullptr; });
    check(loads == 1 && errors == 1, "worker continues successfully after failed job");
    check(std::filesystem::file_size(temp.path / "Display-0002.png") > 0, "real PNG encoder produced image");
    good.reset();

    // A directory at the PNG destination forces failure after the OBJ was written.
    std::filesystem::create_directory(temp.path / "Display-0003.png");
    auto png_failure = Display::Create(1, 1, 0, 0, 0);
    png_failure->Bake();
    wait_for([] { return errors == 2; });
    check(!png_failure->GetXplmObj() && loads == 1, "PNG failure remains local and skips SDK load");
    png_failure.reset();

    std::vector<DisplayPtr> retired;
    for (int i = 0; i < 12; ++i) {
        auto item = Display::Create(1, 1, 0, 0, 0);
        item->Bake();
        retired.push_back(std::move(item));
    }
    retired.clear();
    wait_for([] { return Display::active_displays() == 0; });
    check(loads == 1, "retired queued displays never reach SDK load");
    Finalize();
    Finalize();

    // Stop with an externally owned job queued/in flight; releasing it must not leak.
    auto pending = Display::Create(1, 1, 0, 0, 0);
    pending->Bake();
    Finalize();
    pending.reset();
    check(Display::active_displays() == 0, "shutdown releases queue ownership for surviving owner");
    auto restarted = Display::Create(1, 1, 0, 0, 0);
    restarted->Bake();
    wait_for([&] { return restarted->GetXplmObj() != nullptr; });
    restarted.reset();
    Finalize();
    check(Display::active_displays() == 0 && loads == 2, "worker restarts and finalizes cleanly");
}
