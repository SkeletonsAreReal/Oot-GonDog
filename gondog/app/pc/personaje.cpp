// Personaje de GonDog desde la PC, para quien ya comprimió las texturas: se arrastra encima la carpeta original
// romfs.o2n-image, con la tarjeta de la Switch puesta. Mismo motor que la app (source/mods.cpp). No trae nada del juego.
#include <dirent.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <thread>

#include "core.hpp"
#include "net.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;
using std::string;

HttpResult http_get(const string&, const std::atomic<bool>*, long) { return {}; }
namespace title {
void sha256(const void* p, size_t n, uint8_t out[32]) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    core::Bytes m((const uint8_t*)p, (const uint8_t*)p + n);
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t)((uint64_t)n * 8 >> (8 * i)));
    auto r = [](uint32_t x, int k) { return x >> k | x << (32 - k); };
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++) w[i] = m[o + 4 * i] << 24 | m[o + 4 * i + 1] << 16 | m[o + 4 * i + 2] << 8 | m[o + 4 * i + 3];
        for (int i = 16; i < 64; i++)
            w[i] = w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, 32);
        for (int i = 0; i < 64; i++) {
            uint32_t a = v[7] + (r(v[4], 6) ^ r(v[4], 11) ^ r(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            uint32_t b = (r(v[0], 2) ^ r(v[0], 13) ^ r(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 28);
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    for (int i = 0; i < 32; i++) out[i] = h[i / 4] >> (24 - 8 * (i % 4));
}
string installed_cnmt() { return ""; }
Running running() { return No; }
bool read(std::vector<core::File>&, string&) { return false; }
bool install(const std::vector<core::File>&, string&) { return false; }
void begin_work() {}
void end_work() {}
} // namespace title

namespace {
int finish(const string& s, int rc) {
    std::cout << "\n" << s << "\n\nPulsa Enter para cerrar." << std::endl;
    string l;
    std::getline(std::cin, l);
    return rc;
}
bool parts(const fs::path& p) {
    std::error_code e;
    return fs::is_regular_file(p / "0", e) && fs::file_size(p / "0", e) > 1u << 20;
}
// La carpeta de la imagen, o una que la tenga dentro.
string find_parts(fs::path p, int depth = 5) {
    std::error_code e;
    if (fs::is_regular_file(p, e)) p = p.parent_path();
    if (parts(p)) return p.string();
    if (!depth) return "";
    for (fs::directory_iterator i(p, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) {
        std::error_code e2;
        if (!i->is_directory(e2)) continue;
        if (string r = find_parts(i->path(), depth - 1); !r.empty()) return r;
    }
    return "";
}
std::vector<string> cards() {
    std::vector<string> v;
    std::error_code e;
    auto add = [&](const fs::path& p) {
        std::error_code e2;
        if (fs::is_directory(p / core::kGames, e2)) v.push_back(p.string());
    };
    if (const char* t = getenv("GONDOG_TARJETA")) { add(t); return v; }
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS); // lectores vacíos
    for (char c = 'A'; c <= 'Z'; c++)
        if (GetLogicalDrives() >> (c - 'A') & 1) add(string(1, c) + ":\\");
#else
    for (const char* b : {"/run/media", "/media", "/mnt"})
        for (fs::directory_iterator i(b, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) {
            add(i->path());
            std::error_code e2;
            for (fs::directory_iterator k(i->path(), fs::directory_options::skip_permission_denied, e2), end2; !e2 && k != end2; k.increment(e2)) add(k->path());
        }
#endif
    return v;
}
} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::cout << "GonDog Personaje: Malon, texturas altas y suelo nítido\n\n";
    string from = argc > 1 ? argv[1] : "";
    std::error_code e;
    if (!from.empty()) from = fs::absolute(from, e).string();
    auto c = cards();
    while (c.empty()) {
        std::cout << "Mete en esta PC la tarjeta SD de la Switch y pulsa Enter." << std::endl;
        string l;
        if (!std::getline(std::cin, l)) return 1;
        c = cards();
    }
    if (c.size() > 1) return finish("Hay más de una tarjeta con el juego. Deja puesta solo la de la Switch.", 1);
    fs::current_path(c[0], e);
    const string game = core::status().folder;
    if (e || game.empty()) return finish("En la tarjeta no está el juego.", 1);
    std::cout << "Tarjeta: " << c[0] << "\n";
    if (from.empty()) {
        std::cout << "\nArrastra aquí la carpeta original del juego (romfs.o2n-image) y pulsa Enter:" << std::endl;
        if (!std::getline(std::cin, from)) return 1;
        while (!from.empty() && strchr(" \r\"'", from.back())) from.pop_back();
        while (!from.empty() && strchr(" \"'", from[0])) from.erase(0, 1);
    }
    const string src = from.empty() ? "" : find_parts(from);
    if (src.empty()) return finish("En esa carpeta no está el juego. Tiene que ser romfs.o2n-image, la que tiene los archivos 0, 1, 2, 3 y 4.", 1);
    std::cout << "Original: " << src << "\n\nCreando. No saques la tarjeta.\n" << std::flush;

    std::atomic<uint64_t> done{0}, total{0};
    std::atomic<bool> stop{false}, end{false};
    mods::Result r;
    std::thread t([&] { r = mods::run(game, diet::check(game), done, total, stop, diet::open_parts(src)); end = true; });
    while (!end) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (uint64_t n = total) std::cout << "\r  " << done * 100 / n << " %   " << std::flush;
    }
    t.join();
    if (r.rc) return finish("No se pudo: " + r.err, 1);
    if (!r.err.empty()) return finish(r.err + "\nMalon sí quedó puesto.", 1);
    return finish("LISTO. Expulsa la tarjeta, ponla en la Switch y abre Zelda.\nPulsa + y - a la vez y entra a Personaje.", 0);
}
