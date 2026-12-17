// g++ -std=c++20 tests/esp_fix_test.cpp && ./a.out
// Prueft die Logik aus den ESP-Fixes ohne Windows/DMA: Sprung-Filter,
// Name-Validierung und W2S-Boxmitte.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cmath>

struct Vec3 { float x, y, z; };

// --- 1:1 aus StaleTracker (Main.cpp), GetTickCount rausgezogen ---
struct Jump {
    Vec3 last_pos{};
    bool seen = false;
    uint8_t jump_rejects = 0;
    void update(const Vec3& p) { last_pos = p; seen = true; jump_rejects = 0; }
    bool reject_jump(const Vec3& pos, float max_units) {
        if (!seen) return false;
        const float dx = pos.x - last_pos.x, dy = pos.y - last_pos.y;
        if (dx*dx + dy*dy <= max_units * max_units) { jump_rejects = 0; return false; }
        if (++jump_rejects >= 2) { jump_rejects = 0; return false; }
        return true;
    }
};

// --- 1:1 aus der Name-Validierung (Main.cpp) ---
static bool validate_name(const uint8_t* e, int32_t want_idx, char* out, int* hp_out)
{
    int32_t e_idx = 0; memcpy(&e_idx, e + 0x0C, 4);
    int32_t e_hp  = 0; memcpy(&e_hp,  e + 0x90, 4);
    if (e_idx != want_idx || e_hp < 0 || e_hp > 250) return false;
    const char* src = (const char*)(e + 0x10);
    int n = 0;
    while (n < 36 && src[n] >= 0x20 && src[n] <= 0x7E) ++n;
    if (n < 2 || (n != 36 && src[n] != '\0')) return false;
    memcpy(out, src, (size_t)n); out[n] = '\0'; *hp_out = e_hp;
    return true;
}

int main()
{
    // === Sprung-Filter ===
    Jump j;
    // Erster Wert wird immer akzeptiert (kein Referenzpunkt)
    assert(!j.reject_jump({1000, 1000, 0}, 400.0f));
    j.update({1000, 1000, 0});

    // Normales Laufen: durch
    assert(!j.reject_jump({1050, 1000, 0}, 400.0f));
    j.update({1050, 1000, 0});

    // Einmaliger Ausreisser (stale pointer): geblockt
    assert(j.reject_jump({9000, 9000, 0}, 400.0f));

    // Zweiter weiter Sprung in Folge = echter Teleport: durchlassen.
    // Das ist der Deadlock-Fix — ohne ihn blieb last_pos fuer immer alt.
    assert(!j.reject_jump({9000, 9000, 0}, 400.0f));

    // Nach einem akzeptierten Wert faengt das Zaehlen von vorn an
    j.update({9000, 9000, 0});
    assert(j.reject_jump({1, 1, 0}, 400.0f));
    assert(!j.reject_jump({1, 1, 0}, 400.0f));

    // Fahrzeug bei 200ms Zyklus (~200 Units) darf nicht gefiltert werden
    Jump v; v.update({0, 0, 0});
    assert(!v.reject_jump({200, 0, 0}, 400.0f));

    // === Name-Validierung ===
    uint8_t e[0xD0];
    char nm[40]; int hp = 0;

    // Gueltiger Eintrag
    memset(e, 0, sizeof(e));
    int32_t idx = 7; memcpy(e + 0x0C, &idx, 4);
    int32_t good_hp = 100; memcpy(e + 0x90, &good_hp, 4);
    memcpy(e + 0x10, "Spieler1", 9);
    assert(validate_name(e, 7, nm, &hp));
    assert(strcmp(nm, "Spieler1") == 0 && hp == 100);

    // Index passt nicht -> verwerfen (falsches name_array / falscher Offset)
    assert(!validate_name(e, 8, nm, &hp));

    // Health ausserhalb 0-250 -> verwerfen
    memset(e, 0, sizeof(e)); memcpy(e + 0x0C, &idx, 4);
    int32_t bad_hp = 999999; memcpy(e + 0x90, &bad_hp, 4);
    memcpy(e + 0x10, "Spieler1", 9);
    assert(!validate_name(e, 7, nm, &hp));

    // Binaermuell im Namen -> verwerfen
    memset(e, 0, sizeof(e)); memcpy(e + 0x0C, &idx, 4);
    memcpy(e + 0x90, &good_hp, 4);
    memcpy(e + 0x10, "\x01\x02\x03", 4);
    assert(!validate_name(e, 7, nm, &hp));

    // Zu kurz (1 Zeichen) -> verwerfen
    memset(e, 0, sizeof(e)); memcpy(e + 0x0C, &idx, 4);
    memcpy(e + 0x90, &good_hp, 4);
    memcpy(e + 0x10, "A", 2);
    assert(!validate_name(e, 7, nm, &hp));

    // Health 0 (toter Spieler) ist gueltig
    memset(e, 0, sizeof(e)); memcpy(e + 0x0C, &idx, 4);
    memcpy(e + 0x10, "Downed", 7);
    assert(validate_name(e, 7, nm, &hp));
    assert(hp == 0);

    // === Boxmitte ===
    // Kopf und Fuss projizieren perspektivisch auf verschiedene X.
    // Alte Formel nahm nur sh.x -> Box seitlich daneben.
    const float sh_x = 900.0f, sf_x = 940.0f, bw = 60.0f;
    const float old_left = sh_x - bw * 0.5f;          // 870
    const float new_left = (sh_x + sf_x) * 0.5f - bw * 0.5f; // 890
    assert(std::fabs(new_left - 890.0f) < 0.01f);
    assert(std::fabs(new_left - old_left - 20.0f) < 0.01f); // 20px Versatz behoben

    // === Kopfhoehe aus echten Daten (update_predictions) ===
    auto head_dz = [](float pos_z, float head_z) {
        float dz = head_z - pos_z;
        if (!(dz > 10.0f && dz < 90.0f)) dz = 70.0f;
        return dz;
    };
    assert(std::fabs(head_dz(100.0f, 170.0f) - 70.0f) < 0.01f); // stehend
    assert(std::fabs(head_dz(100.0f, 145.0f) - 45.0f) < 0.01f); // geduckt
    assert(std::fabs(head_dz(100.0f, 122.0f) - 22.0f) < 0.01f); // liegend
    assert(std::fabs(head_dz(100.0f, 100.0f) - 70.0f) < 0.01f); // head==pos -> Fallback
    assert(std::fabs(head_dz(100.0f, 900.0f) - 70.0f) < 0.01f); // Muell -> Fallback
    assert(std::fabs(head_dz(100.0f,  50.0f) - 70.0f) < 0.01f); // Kopf unter Fuss -> Fallback

    // === Bone-Validierung ===
    auto bone_ok = [](float bx, float by, float bz) {
        return std::isfinite(bx) && std::isfinite(by) && std::isfinite(bz) &&
               std::fabs(bx) <= 200.0f && std::fabs(by) <= 200.0f && std::fabs(bz) <= 200.0f;
    };
    assert(bone_ok(2.0f, -3.0f, 68.0f));      // plausibler Kopf-Offset
    assert(!bone_ok(2.0f, -3.0f, 5000.0f));   // falscher Index
    assert(!bone_ok(NAN, 0.0f, 68.0f));       // stale Matrix
    // Kopf muss ueber dem Becken liegen
    const float head_z = 168.0f, pelvis_z = 128.0f;
    assert(head_z > pelvis_z + 10.0f);
    assert(!(130.0f > pelvis_z + 10.0f));     // Kopf fast auf Beckenhoehe -> verwerfen

    // === stance -> Hoehe ===
    auto stance_h = [](uint8_t s) {
        switch (s) { case 1: return 45.0f; case 2: return 22.0f; default: return 70.0f; }
    };
    assert(stance_h(0) == 70.0f);
    assert(stance_h(1) == 45.0f);
    assert(stance_h(2) == 22.0f);
    assert(stance_h(99) == 70.0f);            // unbekannt -> stehend

    // === Adaptiver Prediction-Deckel ===
    auto cap = [](float interval) {
        float c = interval * 2.0f;
        if (c < 0.02f) c = 0.02f;
        if (c > 0.15f) c = 0.15f;
        return c;
    };
    assert(std::fabs(cap(0.002f) - 0.02f) < 1e-6f);  // 500 Hz DMA -> Untergrenze
    assert(std::fabs(cap(0.030f) - 0.06f) < 1e-6f);  // 33 Hz  -> 60ms
    assert(std::fabs(cap(0.200f) - 0.15f) < 1e-6f);  // 5 Hz   -> Obergrenze
    assert(cap(0.002f) < cap(0.030f));               // schneller DMA = weniger Raten

    printf("alle ESP-Fix-Tests bestanden\n");
    return 0;
}
