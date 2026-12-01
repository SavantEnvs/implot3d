// Shared helpers for the implot3d fuzz harnesses.
//
// implot3d has no file format: its untrusted input is the data an application passes to the plotting
// API (point arrays, counts, ImPlot3DSpec offset/flags, axis limits/ticks/scales, colormaps) plus the
// mouse input Dear ImGui feeds it. Each harness drives a headless Dear ImGui context (no renderer
// backend, no GL) for a few frames with BeginPlot/Setup*/Plot*/EndPlot built from the fuzz bytes.
//
// State: a fresh ImGui + ImPlot3D context is created and destroyed for EVERY input, so nothing an
// input does (item pools, colormaps, style stacks, axis state, the font atlas) leaks into the next one.
// The default font atlas is owned by each context and baked up front in fuzz_begin_context (no renderer
// backend). It is not shared: ImGui 1.93's UpdateTexturesNewFrame asserts on an atlas built outside the
// context that uses it. Rebuilding it per input is what limits these targets to ~150 exec/s.
//
// API contract: Dear ImGui / ImPlot3D IM_ASSERT on caller misuse (Setup* after an item, bad axis or
// enum index, unbalanced Push/Pop, non-positive box scale, duplicate colormap name, arrays shorter than
// `count`). The harnesses keep those arguments inside the documented contract; every value the API
// accepts as data (doubles incl. NaN/Inf, signed spec.Offset, flags, counts) comes from the input.
#pragma once
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "imgui.h"
#include "implot3d.h"

struct FuzzReader {
    const uint8_t* d;
    size_t n;
    template <class T> T get() {
        T v;
        memset(&v, 0, sizeof(v));
        size_t k = n < sizeof(T) ? n : sizeof(T);
        memcpy(&v, d, k);
        d += k;
        n -= k;
        return v;
    }
    bool empty() const { return n == 0; }
    // Arbitrary double (NaN/Inf/huge included: the plotting API accepts any double as data).
    double dbl() { return get<double>(); }
    // A double that is either arbitrary or a "nice" small value, so data lands in a visible range often.
    double val() {
        uint8_t m = get<uint8_t>();
        if (m & 1) return get<double>();
        return (double)get<int16_t>() / 256.0;
    }
    // A finite double, for Setup*/projection arguments (axis limits, rotation angles, probe points):
    // the API takes those as configuration, so NaN/Inf there is caller misuse; data arrays use val().
    double fin() {
        double v = val();
        return isfinite(v) ? v : (double)get<int16_t>();
    }
    std::string str(size_t maxlen) {
        size_t l = get<uint8_t>() % (maxlen + 1);
        std::string s;
        for (size_t i = 0; i < l; i++) {
            char c = get<char>();
            s.push_back(c ? c : ' ');
        }
        return s;
    }
};

// double -> float without the out-of-range-cast UB in the HARNESS (NaN/Inf pass through unchanged).
static inline float tof(double v) {
    if (v > FLT_MAX) return isinf(v) ? (float)v : FLT_MAX;
    if (v < -FLT_MAX) return isinf(v) ? (float)v : -FLT_MAX;
    return (float)v;
}

static void fuzz_begin_context() {
    ImGui::CreateContext();
    ImPlot3D::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);  // no renderer backend: bake the default font up front
}

static void fuzz_end_context() {
    ImPlot3D::DestroyContext();
    ImGui::DestroyContext();
}

// Feed this frame's mouse input and open the frame + host window.
static void fuzz_new_frame(FuzzReader& r) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    io.AddMousePosEvent((float)(r.get<uint16_t>() % 800), (float)(r.get<uint16_t>() % 600));
    uint8_t mb = r.get<uint8_t>();
    io.AddMouseButtonEvent(0, mb & 1);
    io.AddMouseButtonEvent(1, (mb & 2) != 0);
    io.AddMouseButtonEvent(2, (mb & 4) != 0);
    io.AddKeyEvent(ImGuiMod_Ctrl, (mb & 8) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (mb & 16) != 0);
    io.AddMouseWheelEvent((float)r.get<int8_t>() / 16.0f, (float)r.get<int8_t>() / 16.0f);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(780, 580));
    ImGui::Begin("w");
}

static void fuzz_end_frame() {
    ImGui::End();
    ImGui::Render();
}
