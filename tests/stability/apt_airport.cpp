// Created in the wahltho/openSAM fork on 2026-12-16, LGPL-2.1-or-later.
// Synthetic airport records; no third-party scenery assets are distributed.
#include "check.h"
#include "dgs/apt_airport.h"
#include <chrono>
#include <filesystem>
#include <fstream>

void LogMsgImpl(const std::string&) noexcept {}

struct Fixture {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("opensam-apt-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() { std::filesystem::create_directory(dir); }
    ~Fixture() { std::filesystem::remove_all(dir); }
    std::string Write(const char* name, const char* text) {
        const auto path = dir / name;
        std::ofstream out(path);
        out << text;
        out.close();
        check(out.good(), "write synthetic apt.dat");
        return path.string();
    }
};

// Use the existing test friend to release the process-lifetime airport database.
void scenery_test() {
    for (auto& [id, airport] : dgs::AptAirport::apt_airports_)
        delete airport;
    dgs::AptAirport::apt_airports_.clear();
}

int main() {
    Fixture fixture;
    std::vector<dgs::AptJetway> jetways;
    int stands = 0;
    const auto pasi_path = fixture.Write("pasi.dat", R"(I
1200 Synthetic untowered airport regression
1 20 0 0 PASI Synthetic Sitka
1300 57.05283370 -135.36649323 45.1 gate heavy|jets Gate 2 - Cargo Ramp
1301 C cargo
1300 57.05236988 -135.36585578 76.5 gate heavy|jets Gate 1 - Terminal
1301 C airline
1050 135900 ATIS
1051 123600 CTAF
1051 122950 UNICOM
1500 57.05245518 -135.36568172 260.9 0 0 260.9 12.86 193.3
99
)");
    check(dgs::AptAirport::ParseAptDat(pasi_path, false, true, jetways, stands, nullptr),
          "untowered PASI airport retained");
    check(jetways.size() == 1 && stands == 2, "PASI bridge and stands survive tower filter");
    const auto pasi = dgs::AptAirport::LookupAirport("PASI");
    check(pasi && !pasi->autodgs_enabled_, "CTAF/UNICOM do not enable generated DGS");
    check(pasi->has_xp12_jws_ && pasi->stands_[0].has_xp12_jw,
          "PASI terminal stand retains its jetway association");
    check(jetways[0].stand_name == "Gate 1 - Terminal", "bridge has the terminal stand name");
    check(jetways[0].stand_name.data() == pasi->stands_[0].name.data(),
          "bridge name refers to retained airport storage");

    const auto other_path = fixture.Write("other.dat", R"(I
1200 Synthetic regression controls
1 0 0 0 KTWR Towered
1300 40 -100 0 gate jets Tower Gate
1054 118100 Tower
1 0 0 0 KOLD Legacy tower record
1300 41 -100 0 gate jets Legacy Gate
54 11810 Tower
1 0 0 0 KNON Untowered without a jetway
1300 42 -100 0 gate props GA Stand
1051 123600 CTAF
1 0 0 0 KJWO Jetway without a stand
1500 43 -100 0 0 0 0 12 0
1 0 0 0 KOVR Untowered overridden bridge
1300 44 -100 0 gate jets Override Gate
1500 44 -100.0001 90 0 0 90 12 0
1501 custom/bridge.obj
99
)");
    int other_stands = 0;
    check(dgs::AptAirport::ParseAptDat(other_path, false, true, jetways, other_stands, nullptr),
          "control airports parse");
    check(dgs::AptAirport::LookupAirport("KTWR")->autodgs_enabled_, "modern tower still enables DGS");
    check(dgs::AptAirport::LookupAirport("KOLD")->autodgs_enabled_, "legacy tower still enables DGS");
    check(!dgs::AptAirport::LookupAirport("KNON"), "unrelated untowered GA filtering stays unchanged");
    const auto jw_only = dgs::AptAirport::LookupAirport("KJWO");
    check(jw_only && jw_only->stands_.empty() && !jw_only->autodgs_enabled_,
          "bridge without stands survives without enabling guidance");
    check(jetways.size() == 3 && jetways[1].stand_name.empty() && jetways[2].override_1501,
          "unassociated bridges and custom object overrides remain intact");
    check(jetways[0].stand_name == "Gate 1 - Terminal", "PASI name survives subsequent airport parsing");

    const auto duplicate = fixture.Write("global.dat", R"(I
1200 Synthetic lower-priority airport
1 20 0 0 PASI Lower Priority
1054 118100 Tower
1300 57.052 -135.365 0 gate jets Wrong Gate
1500 57.052 -135.365 0 0 0 0 12 0
99
)");
    int duplicate_stands = 0;
    check(!dgs::AptAirport::ParseAptDat(duplicate, false, true, jetways, duplicate_stands, nullptr),
          "global fallback cannot replace custom PASI");
    check(jetways.size() == 3 && duplicate_stands == 0 &&
          dgs::AptAirport::LookupAirport("PASI") == pasi,
          "custom priority prevents duplicate bridges and tower-policy changes");

    const auto ignored = fixture.Write("ignored.dat", R"(I
1200 Synthetic explicitly ignored airport
1 0 0 0 KIGN Ignored
1054 118100 Tower
1300 45 -100 0 gate jets Ignored Gate
1500 45 -100 0 0 0 0 12 0
99
)");
    int ignored_stands = 0;
    check(!dgs::AptAirport::ParseAptDat(ignored, true, true, jetways, ignored_stands, nullptr),
          "explicit no_autodgs marker keeps its existing exclusion semantics");
    check(!dgs::AptAirport::ParseAptDat(ignored, false, true, jetways, ignored_stands, nullptr),
          "explicit exclusion still shadows global fallback");
    check(!dgs::AptAirport::LookupAirport("KIGN") && jetways.size() == 3, "ignored airport stays excluded");

    const auto sam = fixture.Write("sam.dat", R"(I
1200 Synthetic explicit SAM scenery
1 0 0 0 KSAM Untowered explicit SAM
1300 46 -100 0 gate jets SAM Gate
99
)");
    int sam_stands = 0;
    check(dgs::AptAirport::ParseAptDat(sam, false, false, jetways, sam_stands, nullptr),
          "explicit SAM airport still bypasses tower filtering");
    check(dgs::AptAirport::LookupAirport("KSAM")->autodgs_enabled_ && sam_stands == 1,
          "explicit SAM guidance eligibility unchanged");

    dgs::AptAirport::LoadingFinished();
    check(dgs::AptAirport::LocateAirport({57.05236988, -135.36585578}) == pasi,
          "untowered PASI is identifiable by stand position");
    check(jetways[0].stand_name == "Gate 1 - Terminal", "stand-name lifetime extends through spatial indexing");
    jetways.clear();
    scenery_test();
}
