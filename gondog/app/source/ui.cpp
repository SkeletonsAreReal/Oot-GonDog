#include "ui.hpp"

#include <algorithm>
#include <map>

#include "icons.hpp"
#include "stb_image.h"

namespace ui {
Tokens T;
float g_time = 0;

// Pergamino: los colores del menú del juego y de la web.
void init_tokens() {
    T = {rd::hex(0x3A2110), rd::hex(0x62401F), rd::hex(0x3A2110, 0.38f), rd::hex(0x3A2110, 0.30f),
         rd::hex(0x33581F), rd::hex(0xF7CD60), rd::hex(0xF3E2BB), rd::hex(0x000000, 0.50f), rd::hex(0x3A2110, 0.11f)};
}
rd::Tex asset(const char* name) {
    static std::map<std::string, rd::Tex> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    auto b = plat::asset(name);
    rd::Tex t;
    int w, h, c;
    if (stbi_uc* px = b.empty() ? nullptr : stbi_load_from_memory(b.data(), (int)b.size(), &w, &h, &c, 4)) {
        t = rd::upload_rgba(w, h, px);
        stbi_image_free(px);
    }
    return cache[name] = t;
}
// La hoja entera se arma una vez por tamaño: borde roto en los lados y centro repetido, fundidos para que no haya costura.
struct Sheet { rd::Tex t; float used; };
static rd::Tex sheet(int w, int h) {
    static std::map<std::pair<int, int>, Sheet> cache;
    auto k = std::make_pair(w, h);
    if (auto it = cache.find(k); it != cache.end()) { it->second.used = g_time; return it->second.t; }
    static int tw = 0, th = 0, mw = 0, mh = 0;
    static stbi_uc *paper = nullptr, *frame = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        int c;
        auto a = plat::asset("hoja.png"), b = plat::asset("marco.png");
        if (!a.empty()) paper = stbi_load_from_memory(a.data(), (int)a.size(), &tw, &th, &c, 4);
        if (!b.empty()) frame = stbi_load_from_memory(b.data(), (int)b.size(), &mw, &mh, &c, 4);
    }
    if (!paper || w < 8 || h < 8) return {};
    struct At { int a, b, k; }; // dos lugares del papel y cuánto pesa el segundo (0..256)
    auto axis = [](int len, int size) {
        const int C = 42, c = std::min(C, len / 2), F = std::min(20, c / 2);
        std::vector<At> v(len);
        for (int i = 0; i < len; i++) {
            int mid = i < C ? i : C + (i - C) % (size - 2 * C), end = size - (len - i);
            v[i] = i < len - c ? At{mid, mid, 0} : At{mid, end, std::min(256, (i - (len - c) + 1) * 256 / std::max(1, F))};
        }
        return v;
    };
    auto X = axis(w, tw), Y = axis(h, th);
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const At &u = X[x], &v = Y[y];
            const uint8_t *p = paper + (v.a * tw + u.a) * 4, *q = paper + (v.a * tw + u.b) * 4, *r = paper + (v.b * tw + u.a) * 4, *s = paper + (v.b * tw + u.b) * 4;
            for (int c = 0; c < 4; c++)
                px[((size_t)y * w + x) * 4 + c] = ((p[c] * (256 - u.k) + q[c] * u.k) * (256 - v.k) + (r[c] * (256 - u.k) + s[c] * u.k) * v.k) >> 16;
        }
    if (frame && w >= 280 && h >= 180) {
        const int M = 14, fw = w - 2 * M, fh = h - 2 * M;
        for (int y = 0; y < fh; y++)
            for (int x = 0; x < fw; x++) {
                int fx = x < mw / 2 ? x : x >= fw - mw / 2 ? mw - (fw - x) : mw / 2, fy = y < mh / 2 ? y : y >= fh - mh / 2 ? mh - (fh - y) : mh / 2;
                const uint8_t* f = frame + (fy * mw + fx) * 4;
                uint8_t* d = &px[((size_t)(y + M) * w + x + M) * 4];
                for (int c = 0; c < 3; c++) d[c] += (f[c] - d[c]) * f[3] / 300;
            }
    }
    if (cache.size() >= 20) {
        auto old = cache.begin();
        for (auto it = cache.begin(); it != cache.end(); ++it) if (it->second.used < old->second.used) old = it;
        rd::destroy(old->second.t);
        cache.erase(old);
    }
    rd::Tex t = rd::upload_rgba(w, h, px.data());
    cache[k] = {t, g_time};
    return t;
}

void Focus::to(float X, float Y, float W, float H, float R, float dt) {
    if (!init) {
        x.x = X; y.x = Y; w.x = W; h.x = H; r.x = R;
        init = true;
    }
    x.step(X, dt); y.step(Y, dt); w.step(W, dt); h.step(H, dt); r.step(R, dt);
    glow = approach(glow, 1, 8, dt);
}

// Punta roja a cada lado, como en el menú del juego.
static void tips(float x, float y, float w, float h, float a) {
    const Color red = rd::hex(0x7D1F14, a);
    for (int s = 0; s < 2; s++)
        for (float i = 0; i < 9; i++) {
            float px = s ? x + w + 9 - i : x - 9 + i, k = (9 - i) * 0.9f;
            rd::rect(px - 0.5f, y + h / 2 - k, 1.5f, k * 2, 0, red);
        }
}

void Focus::draw(float alpha) {
    if (!init) return;
    const float pulse = 0.5f + 0.5f * sinf(g_time * 3.2f), a = alpha * glow, R = std::min(r.x, 10.f);
    rd::glow(x.x - 3, y.x - 3, w.x + 6, h.x + 6, R + 3, 14, rd::hex(0xFFE278, (0.45f + 0.30f * pulse) * a));
    rd::stroke(x.x - 3, y.x - 3, w.x + 6, h.x + 6, R + 3, 3, rd::hex(0x7D1F14, a));
    tips(x.x - 2, y.x, w.x + 4, h.x, a);
}

void bar(float x, float y, float w, float h, float a) {
    rd::rect_grad(x, y, w, h, 8, rd::hex(0xFBDC86, a), rd::hex(0xF3C550, a));
    rd::stroke(x + 2, y + 2, w - 4, h - 4, 6, 1.5f, rd::hex(0xFFF3BE, 0.75f * a));
    rd::stroke(x, y, w, h, 8, 2, rd::hex(0x86541A, a));
}

rd::Tex glyph(int id, bool filled) {
    static std::map<std::pair<int, bool>, rd::Tex> cache;
    auto k = std::make_pair(id, filled);
    auto it = cache.find(k);
    if (it != cache.end()) return it->second;
    const int S = 96;
    auto px = draw_glyph_mask(id, S, filled);
    return cache[k] = rd::upload_rgba(S, S, px.data());
}

void icon(int id, float cx, float cy, float size, Color c, bool filled) {
    rd::mask(glyph(id, filled), cx - size / 2, cy - size / 2, size, size, c);
}

void panel(float x, float y, float w, float h, float, float a, bool) {
    // El papel tiene el borde roto: se agranda un poco para que lo escrito quede donde estaba.
    x -= 8; y -= 8; w += 16; h += 16;
    rd::shadow(x + 10, y + 10, w - 20, h - 20, 10, 16, rd::alpha(T.shadow, a), 7);
    if (rd::Tex t = sheet((int)lroundf(w), (int)lroundf(h))) rd::image(t, x, y, t.w, t.h, 0, a);
    else rd::rect(x + 8, y + 8, w - 16, h - 16, 8, rd::hex(0xDFC48F, a));
    if (w > 420 && h > 400) rd::image(asset("rosa.png"), x + (w - 340) / 2, y + (h - 340) / 2, 340, 340, 0, 0.55f * a);
}

void button(float x, float y, float w, float h, const std::string& label, int gid, bool primary, float alpha) {
    if (primary) bar(x, y, w, h, alpha);
    else {
        rd::rect(x, y, w, h, 8, rd::alpha(T.field, alpha));
        rd::stroke(x, y, w, h, 8, 1.5f, rd::alpha(T.line, alpha));
    }
    Color fg = rd::alpha(T.text, alpha);
    float tw = rd::text_w(label, 24, true), gw = gid >= 0 ? 34 : 0, sx = x + (w - tw - gw) / 2;
    if (gid >= 0) icon(gid, sx + 12, y + h / 2, 24, fg);
    rd::text(label, sx + gw, y + h / 2 - 17, 24, fg, rd::Left, 0, true);
}

void chip(float x, float y, float w, float h, const std::string& label, bool selected) {
    if (selected) bar(x, y, w, h);
    else {
        rd::rect(x, y, w, h, 8, T.field);
        rd::stroke(x, y, w, h, 8, 1, T.line);
    }
    rd::text(label, x + w / 2, y + h / 2 - 13, 18, T.text, rd::Center, w - 16, selected);
}

void spinner(float cx, float cy, float r, Color c) {
    for (int i = 0; i < 10; i++) {
        float a = g_time * 5.0f + i * 0.628f;
        float k = (i + 1) / 10.0f;
        rd::circle(cx + cosf(a) * r, cy + sinf(a) * r, 2.0f + 2.5f * k, rd::alpha(c, k));
    }
}

void btn_badge(float x, float y, const char* b, float size) {
    // Pastilla para ZL/ZR/+/−, círculo para letras.
    float tw = rd::text_w(b, size * 0.56f, true);
    float w = std::max(size, tw + size * 0.55f);
    rd::rect(x, y, w, size, size / 2, T.text);
    rd::text(b, x + w / 2, y + size * 0.5f - size * 0.40f, size * 0.56f, T.on_accent,
             rd::Center, 0, true);
}

static float badge_w(const std::string& b, float size) {
    return std::max(size, rd::text_w(b, size * 0.56f, true) + size * 0.55f);
}

float hints_width(const std::vector<std::pair<std::string, std::string>>& h) {
    float w = 0;
    for (auto& [b, l] : h) w += badge_w(b, 26) + 8 + rd::text_w(l, 18) + 22;
    return w + 20;
}

void hints(const std::vector<std::pair<std::string, std::string>>& h, float alpha) {
    if (h.empty()) return;
    float w = hints_width(h);
    float x = plat::W - 24 - w, y = plat::H - 24 - 46;
    rd::push(0, 0, 1, alpha);
    panel(x, y, w, 46, 23, 1, true);
    float cx = x + 16;
    for (auto& [b, l] : h) {
        btn_badge(cx, y + 10, b.c_str(), 26);
        cx += badge_w(b, 26) + 8;
        rd::text(l, cx, y + 9, 18, T.text);
        cx += rd::text_w(l, 18) + 22;
    }
    rd::pop();
}

bool hit(const Input& in, float x, float y, float w, float h) {
    return in.tx >= x && in.tx < x + w && in.ty >= y && in.ty < y + h;
}
} // namespace ui
