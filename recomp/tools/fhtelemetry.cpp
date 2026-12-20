// fhtelemetry: what the bezel reads from work RAM, for RAM dumps of fhrun --dump-hwram.
//   fhtelemetry hwram02500.bin [hwram02700.bin ...]
#include "telemetry.h"
#include <cstdio>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: fhtelemetry hwram.bin...\n"); return 2; }
    TelemetryReader reader;
    GameTelemetry t;
    std::vector<uint8_t> ram(1 << 20);
    for (int i = 1; i < argc; i++) {
        FILE* f = std::fopen(argv[i], "rb");
        if (!f || std::fread(ram.data(), 1, ram.size(), f) != ram.size()) {
            std::fprintf(stderr, "cannot read 1 MB from %s\n", argv[i]);
            if (f) std::fclose(f);
            return 1;
        }
        std::fclose(f);
        reader.update(ram.data(), t);
        std::printf("%s valid=%d stage=%u lives=%d weapon=%d lv=%d speed=%d craw=%d ow=%d(%.2f) warn=%d score=%u\n",
                    argv[i], t.valid, t.stage, t.lives, t.weapon, t.weapon_level, t.speed, t.craw,
                    t.overweapon_active ? 1 : 0, t.overweapon_energy, t.boss_warning ? 1 : 0, t.score);
    }
    return 0;
}
