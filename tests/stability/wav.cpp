#include "check.h"
#include "temp_dir.h"
#include <numbers>
#include <fstream>
#include <cstring>
#include "jetway.h"
void ReadWav(const std::string&, Sound&);
void LogMsgImpl(const std::string&) noexcept {}
static void u32(std::ofstream& file, unsigned value) {
    for (int i = 0; i < 4; ++i) file.put(static_cast<char>(value >> (8 * i)));
}
static void u16(std::ofstream& file, unsigned value) {
    file.put(static_cast<char>(value)); file.put(static_cast<char>(value >> 8));
}
static void fixture(const std::filesystem::path& path, bool data, bool truncated = false) {
    std::ofstream file(path, std::ios::binary);
    file.write("RIFF", 4); u32(file, 40); file.write("WAVEfmt ", 8); u32(file, 16);
    u16(file, 1); u16(file, 1); u32(file, 44100); u32(file, 88200); u16(file, 2); u16(file, 16);
    file.write(data ? "data" : "JUNK", 4); u32(file, data ? 4 : 0x01010101);
    if (data && !truncated) file.write("\1\2\3\4", 4);
}
int main() {
    TempDir temp;
    Sound sound{};
    fixture(temp.path / "nonterminated.wav", false);
    ReadWav((temp.path / "nonterminated.wav").string(), sound);
    check(!sound.data, "nonterminated FourCC is bounded and missing data is rejected");
    fixture(temp.path / "valid.wav", true);
    ReadWav((temp.path / "valid.wav").string(), sound);
    check(sound.data && sound.size == 4 && sound.sample_rate == 44100 && sound.num_channels == 1,
          "valid PCM still loads with unchanged metadata");
    check(std::memcmp(sound.data, "\1\2\3\4", 4) == 0, "PCM bytes unchanged");
    std::free(sound.data);
    fixture(temp.path / "truncated.wav", true, true);
    ReadWav((temp.path / "truncated.wav").string(), sound);
    check(!sound.data, "short PCM payload is rejected");
}
