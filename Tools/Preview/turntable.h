// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>
#include <json-c/json.h>
#include <zlib.h>

// Preview-only portrait for the vertex-coloured meshes exported by Tools/Basecamp/scout.py.
// Rasterize on pose changes only. A single RGBA texture per outfit keeps a long drag from
// leaving hundreds of angle-specific entries in RmlUi's document texture cache.
class Turntable
{
    using Byte = unsigned char;
    struct Vertex { float x, y, z, r, g, b; };
    std::vector<Vertex> vertices;
    float lastYaw = NAN;
    float lastZoom = NAN;

    static bool Decode(std::string_view text, std::vector<Byte>& data)
    {
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        if (text.empty() || text.size() % 4) return false;
        unsigned bits = 0, count = 0;
        std::vector<Byte> packed;
        for (char c : text)
        {
            if (c == '=') break;
            auto n = alphabet.find(c);
            if (n == alphabet.npos) return false;
            bits = bits << 6 | unsigned(n);
            count += 6;
            if (count >= 8)
            {
                count -= 8;
                packed.push_back(Byte(bits >> count));
            }
        }
        uLongf length = uLongf(data.size());
        return uncompress(data.data(), &length, packed.data(), uLong(packed.size())) == Z_OK && length == data.size();
    }

    static Byte Display(float linear)
    {
        static const auto table = [] {
            std::array<Byte, 4096> lut{};
            for (size_t i = 0; i < lut.size(); ++i)
            {
                const double x = double(i) / (lut.size()-1);
                lut[i] = Byte(.5 + 255 * (x < .0031308 ? 12.92*x : 1.055*std::pow(x, 1./2.4)-.055));
            }
            return lut;
        }();
        return table[std::clamp(int(linear * (4095.f / 255.f) + .5f), 0, 4095)];
    }

public:
    static constexpr int Size = 1024;
    std::string id;

    bool Load(const std::string& bytes)
    {
        if (bytes.size() > 1024*1024) return false;
        std::unique_ptr<json_object, decltype(&json_object_put)> root(json_tokener_parse(bytes.c_str()), json_object_put);
        const auto get = [](json_object* obj, const char* key) { return json_object_object_get(obj, key); };
        auto* format = get(root.get(), "format");
        auto* pieces = get(root.get(), "pieces");
        if (!json_object_is_type(format, json_type_string) || std::string_view(json_object_get_string(format)) != "northbound-1" ||
            !json_object_is_type(pieces, json_type_array) || json_object_array_length(pieces) > 32) return false;
        for (size_t i = 0; i < json_object_array_length(pieces); ++i)
        {
            auto* part = json_object_array_get_idx(pieces, i);
            int faces = json_object_get_int(get(part, "faces"));
            auto* encoded = get(part, "vertices");
            if (faces < 1 || faces > 32000 || vertices.size() + faces*3 > 96000 || !json_object_is_type(encoded, json_type_string)) return false;
            std::vector<Byte> raw(faces * 27);
            if (!Decode(json_object_get_string(encoded), raw)) return false;
            for (size_t j = 0; j < raw.size(); j += 9)
            {
                const Byte* p = raw.data()+j;
                auto coordinate = [&](int k) { return int16_t(p[k] | (p[k+1] << 8)) / 100.f; };
                Vertex v{coordinate(2),coordinate(0),coordinate(4),float(p[6]),float(p[7]),float(p[8])};
                if (std::max({std::abs(v.x),std::abs(v.y),std::abs(v.z)}) > 120) return false;
                vertices.push_back(v);
            }
        }
        return !vertices.empty();
    }

    bool Draw(float yaw, float zoom, std::vector<Byte>& rgba)
    {
        if (!std::isfinite(yaw) || !std::isfinite(zoom) || (yaw == lastYaw && zoom == lastZoom)) return false;
        lastYaw = yaw;
        lastZoom = zoom;
        // Match the 54 mm lens and 36 mm sensor of the fallback renders. Oversample
        // silhouettes independently of the GL target's single-sample UI pass.
        constexpr int N = Size * 2;
        struct Sample { float depth; Byte r, g, b, a; };
        std::vector<Sample> samples(N*N);
        const float angle = std::fmod(yaw,360.f) * .01745329252f, s = std::sin(angle), c = std::cos(angle);
        zoom = std::clamp(zoom, 1.f, 2.f);
        auto project = [&](Vertex v) {
            float inv = 1.f / (300 + v.x*s + v.y*c);
            float scale = N * 1.5f * zoom * inv;
            return Vertex{N*.5f + (v.x*c-v.y*s)*scale, N*(.5f+.42f*(zoom-1))-v.z*scale, inv, v.r, v.g, v.b};
        };
        int64_t budget = 128LL * N * N;
        for (size_t i = 0; i < vertices.size(); i+=3)
        {
            const Vertex a = project(vertices[i]), b = project(vertices[i+1]), d = project(vertices[i+2]);
            int x0 = std::max(0,int(std::min({a.x,b.x,d.x}))), x1 = std::min(N-1,int(std::max({a.x,b.x,d.x})));
            int y0 = std::max(0,int(std::min({a.y,b.y,d.y}))), y1 = std::min(N-1,int(std::max({a.y,b.y,d.y})));
            if (x1 < x0 || y1 < y0) continue;
            const float area = (b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x);
            if (std::abs(area) < .0001f) continue;
            budget -= (x1-x0+1)*(y1-y0+1);
            if (budget < 0) throw std::runtime_error("Turntable overdraw budget exceeded");
            for (int y=y0; y<=y1; ++y)
                for (int x=x0; x<=x1; ++x)
                {
                    float dx = x+.5f-a.x, dy = y+.5f-a.y;
                    float v = (dx*(d.y-a.y)-dy*(d.x-a.x))/area;
                    float w = (dy*(b.x-a.x)-dx*(b.y-a.y))/area;
                    float u = 1-v-w;
                    if (u < 0 || v < 0 || w < 0) continue;
                    Sample& pixel = samples[y*N+x];
                    u *= a.z; v *= b.z; w *= d.z;
                    float depth = u+v+w;
                    if (depth <= pixel.depth) continue;
                    auto channel = [&](float l, float m, float r) { return Display((l*u+m*v+r*w)/depth); };
                    pixel = {depth,channel(a.r,b.r,d.r),channel(a.g,b.g,d.g),channel(a.b,b.b,d.b),255};
                }
        }
        rgba.resize(Size*Size*4);
        for (int y=0; y<Size; ++y)
            for (int x=0; x<Size; ++x)
            {
                const Sample* p = samples.data()+2*(y*N+x);
                auto mean = [&](Byte Sample::*ch) { return Byte((p[0].*ch+p[1].*ch+p[N].*ch+p[N+1].*ch+2)/4); };
                Byte* dst = rgba.data()+4*(y*Size+x);
                dst[0]=mean(&Sample::r); dst[1]=mean(&Sample::g); dst[2]=mean(&Sample::b); dst[3]=mean(&Sample::a);
            }
        return true;
    }
};
