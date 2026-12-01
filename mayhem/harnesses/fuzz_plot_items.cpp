// fuzz_plot_items: the item plotting API — PlotScatter / PlotLine / PlotTriangle / PlotQuad / PlotText /
// PlotImage / PlotDummy with an ImPlot3DSpec built from the input (signed Offset — the 987afca
// negative-offset fix in IndexerIdx —, item flags, marker, per-index color/size arrays), over 1-3
// frames of BeginPlot/EndPlot with fuzzed plot flags, axis limits/scales/rotation and mouse input.
// See fuzz_common.h for the context/state model and the API-contract notes.
#include "fuzz_common.h"

static void plot_items(FuzzReader& r) {
    int items = r.get<uint8_t>() % 5;
    for (int it = 0; it < items; it++) {
        uint8_t kind = r.get<uint8_t>() % 8;
        int count = r.get<uint8_t>() % 65;
        std::vector<double> xs(count), ys(count), zs(count);
        for (int i = 0; i < count; i++) {
            xs[i] = r.val();
            ys[i] = r.val();
            zs[i] = r.val();
        }
        ImPlot3DSpec spec;
        spec.Offset = r.get<int32_t>();
        spec.Flags = r.get<uint16_t>();
        spec.Marker = (int)(r.get<uint8_t>() % (ImPlot3DMarker_COUNT + 2)) - 2;
        uint8_t opts = r.get<uint8_t>();
        if (opts & 1) spec.LineWeight = (float)(r.get<uint8_t>()) / 16.0f;
        if (opts & 2) spec.MarkerSize = (float)(r.get<uint8_t>()) / 8.0f;
        if (opts & 4) spec.FillAlpha = (float)(r.get<uint8_t>()) / 255.0f;
        // Per-index arrays must have `count` entries (PlotMesh documents other sizes; not used here).
        std::vector<ImU32> line_cols, fill_cols, mfill_cols, mline_cols;
        std::vector<float> msizes;
        if (opts & 8) { line_cols.resize(count); for (auto& c : line_cols) c = r.get<uint32_t>(); spec.LineColors = line_cols.data(); }
        if (opts & 16) { fill_cols.resize(count); for (auto& c : fill_cols) c = r.get<uint32_t>(); spec.FillColors = fill_cols.data(); }
        if (opts & 32) { msizes.resize(count); for (auto& s : msizes) s = (float)r.get<uint8_t>() / 8.0f; spec.MarkerSizes = msizes.data(); }
        if (opts & 64) { mfill_cols.resize(count); for (auto& c : mfill_cols) c = r.get<uint32_t>(); spec.MarkerFillColors = mfill_cols.data(); }
        if (opts & 128) { mline_cols.resize(count); for (auto& c : mline_cols) c = r.get<uint32_t>(); spec.MarkerLineColors = mline_cols.data(); }
        if (count == 0 && (opts & 0xf8)) {  // vector::data() of an empty vector may be null; keep arrays non-null-or-unset
            spec.LineColors = spec.FillColors = spec.MarkerFillColors = spec.MarkerLineColors = nullptr;
            spec.MarkerSizes = nullptr;
        }
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "i%d##%u", it, (unsigned)(r.get<uint8_t>() % 3));
        switch (kind) {
            case 0: ImPlot3D::PlotScatter(lbl, xs.data(), ys.data(), zs.data(), count, spec); break;
            case 1: ImPlot3D::PlotLine(lbl, xs.data(), ys.data(), zs.data(), count, spec); break;
            case 2: ImPlot3D::PlotTriangle(lbl, xs.data(), ys.data(), zs.data(), count, spec); break;
            case 3: ImPlot3D::PlotQuad(lbl, xs.data(), ys.data(), zs.data(), count, spec); break;
            case 4: {
                std::vector<float> fx(count), fy(count), fz(count);
                for (int i = 0; i < count; i++) { fx[i] = tof(xs[i]); fy[i] = tof(ys[i]); fz[i] = tof(zs[i]); }
                ImPlot3D::PlotLine(lbl, fx.data(), fy.data(), fz.data(), count, spec);
                break;
            }
            case 5: {
                std::string t = r.str(24);
                double x = r.val(), y = r.val(), z = r.val(), a = r.val();
                ImPlot3D::PlotText(t.c_str(), x, y, z, a, ImVec2((float)r.get<int8_t>(), (float)r.get<int8_t>()));
                break;
            }
            case 6: {
                ImPlot3DPoint c(r.val(), r.val(), r.val()), u(r.val(), r.val(), r.val()), v(r.val(), r.val(), r.val());
                spec.LineColors = spec.FillColors = spec.MarkerFillColors = spec.MarkerLineColors = nullptr;
                spec.MarkerSizes = nullptr;
                ImPlot3D::PlotImage(lbl, ImTextureRef((ImTextureID)1), c, u, v, ImVec2(0, 0), ImVec2(1, 1), ImVec4(1, 1, 1, 1), spec);
                break;
            }
            case 7: {
                spec.LineColors = spec.FillColors = spec.MarkerFillColors = spec.MarkerLineColors = nullptr;
                spec.MarkerSizes = nullptr;
                ImPlot3D::PlotDummy(lbl, spec);
                break;
            }
        }
    }
}

static void frame(FuzzReader& r) {
    fuzz_new_frame(r);
    uint16_t pf = r.get<uint16_t>() & 0x3ff;
    if (ImPlot3D::BeginPlot("plot", ImVec2(-1, 0), pf)) {
        uint8_t s = r.get<uint8_t>();
        ImPlot3DCond cond = (s & 0x80) ? ImPlot3DCond_Always : ImPlot3DCond_Once;
        if (s & 1) ImPlot3D::SetupAxesLimits(r.fin(), r.fin(), r.fin(), r.fin(), r.fin(), r.fin(), cond);
        if (s & 2)
            for (int a = 0; a < ImAxis3D_COUNT; a++) ImPlot3D::SetupAxisScale(a, r.get<uint8_t>() % 3);
        if (s & 4) ImPlot3D::SetupBoxRotation(r.fin(), r.fin(), (s & 8) != 0, cond);
        if (s & 16) {  // SetupBoxScale contract: all ratios > 0
            double bx = 0.05 + r.get<uint8_t>() / 64.0, by = 0.05 + r.get<uint8_t>() / 64.0, bz = 0.05 + r.get<uint8_t>() / 64.0;
            ImPlot3D::SetupBoxScale(bx, by, bz);
        }
        if (s & 32) {
            uint16_t af = r.get<uint16_t>();
            ImPlot3D::SetupAxes("x", "y", "z", af & 0x1ff, (af >> 3) & 0x1ff, (af >> 6) & 0x1ff);
        }
        if (s & 64) ImPlot3D::SetupLegend(r.get<uint8_t>() & 0xf, r.get<uint8_t>() & 0x7);
        plot_items(r);
        ImPlot3D::EndPlot();
    }
    fuzz_end_frame();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzz_begin_context();
    FuzzReader r{data, size};
    int frames = 1 + (r.get<uint8_t>() % 3);
    for (int f = 0; f < frames; f++) frame(r);
    fuzz_end_context();
    return 0;
}
