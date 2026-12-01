// fuzz_plot_surface_mesh: PlotSurface (x_count*y_count grid, colormap scale range, NaN handling) and
// PlotMesh (vertex arrays + index buffer, per-corner/per-vertex colors) with fuzzed data, flags,
// spec.Offset and colormap, over 1-3 headless frames. See fuzz_common.h for the context/state model.
#include "fuzz_common.h"

static void plot_surface(FuzzReader& r, int it) {
    int xc = 2 + r.get<uint8_t>() % 15;
    int yc = 2 + r.get<uint8_t>() % 15;
    int n = xc * yc;
    std::vector<double> xs(n), ys(n), zs(n);
    uint8_t layout = r.get<uint8_t>();
    for (int i = 0; i < n; i++) {
        if (layout & 1) {  // a regular grid, the documented use
            xs[i] = i % xc;
            ys[i] = i / xc;
        } else {
            xs[i] = r.val();
            ys[i] = r.val();
        }
        zs[i] = r.val();
    }
    ImPlot3DSpec spec;
    spec.Offset = r.get<int32_t>();
    spec.Flags = r.get<uint16_t>();
    spec.Marker = (int)(r.get<uint8_t>() % (ImPlot3DMarker_COUNT + 2)) - 2;
    std::vector<ImU32> fill;
    if (layout & 2) { fill.resize(n); for (auto& c : fill) c = r.get<uint32_t>(); spec.LineColors = fill.data(); }  // getter.Count == x_count*y_count entries
    double smin = 0, smax = 0;
    if (layout & 4) { smin = r.val(); smax = r.val(); }
    char lbl[16];
    snprintf(lbl, sizeof(lbl), "s%d", it);
    ImPlot3D::PlotSurface(lbl, xs.data(), ys.data(), zs.data(), xc, yc, smin, smax, spec);
}

static void plot_mesh(FuzzReader& r, int it) {
    int vc = 1 + r.get<uint8_t>() % 64;
    int ic = 3 * (r.get<uint8_t>() % 33);  // contract: idx_count is a multiple of 3
    std::vector<double> xs(vc), ys(vc), zs(vc);
    for (int i = 0; i < vc; i++) { xs[i] = r.val(); ys[i] = r.val(); zs[i] = r.val(); }
    std::vector<unsigned int> idx(ic ? ic : 1);
    for (int i = 0; i < ic; i++) idx[i] = r.get<uint8_t>() % vc;  // contract: indices < vtx_count
    ImPlot3DSpec spec;
    spec.Offset = r.get<int32_t>();
    spec.Flags = r.get<uint16_t>();
    spec.Marker = (int)(r.get<uint8_t>() % (ImPlot3DMarker_COUNT + 2)) - 2;
    uint8_t opts = r.get<uint8_t>();
    // Per the PlotMesh doc: Fill/LineColors have idx_count entries, Marker*Colors vtx_count entries.
    std::vector<ImU32> fill(ic ? ic : 1), line(ic ? ic : 1), mfill(vc), mline(vc);
    for (auto& c : fill) c = r.get<uint32_t>();
    for (auto& c : mfill) c = r.get<uint32_t>();
    if ((opts & 1) && ic) spec.FillColors = fill.data();
    if ((opts & 2) && ic) { for (auto& c : line) c = r.get<uint32_t>(); spec.LineColors = line.data(); }
    if (opts & 4) spec.MarkerFillColors = mfill.data();
    if (opts & 8) { for (auto& c : mline) c = r.get<uint32_t>(); spec.MarkerLineColors = mline.data(); }
    char lbl[16];
    snprintf(lbl, sizeof(lbl), "m%d", it);
    if (opts & 16) {
        std::vector<float> fx(vc), fy(vc), fz(vc);
        for (int i = 0; i < vc; i++) { fx[i] = tof(xs[i]); fy[i] = tof(ys[i]); fz[i] = tof(zs[i]); }
        ImPlot3D::PlotMesh(lbl, fx.data(), fy.data(), fz.data(), idx.data(), vc, ic, spec);
    } else {
        ImPlot3D::PlotMesh(lbl, xs.data(), ys.data(), zs.data(), idx.data(), vc, ic, spec);
    }
}

static void frame(FuzzReader& r) {
    fuzz_new_frame(r);
    uint16_t pf = r.get<uint16_t>() & 0x3ff;
    uint8_t cm = r.get<uint8_t>();
    ImPlot3D::PushColormap(cm % ImPlot3D::GetColormapCount());
    if (ImPlot3D::BeginPlot("plot", ImVec2(-1, 0), pf)) {
        uint8_t s = r.get<uint8_t>();
        if (s & 1) ImPlot3D::SetupAxesLimits(r.fin(), r.fin(), r.fin(), r.fin(), r.fin(), r.fin(), ImPlot3DCond_Always);
        if (s & 2)
            for (int a = 0; a < ImAxis3D_COUNT; a++) ImPlot3D::SetupAxisScale(a, r.get<uint8_t>() % 3);
        if (s & 4) ImPlot3D::SetupBoxRotation(r.fin(), r.fin(), (s & 8) != 0, ImPlot3DCond_Always);
        int items = 1 + r.get<uint8_t>() % 3;
        for (int it = 0; it < items; it++) {
            if (r.get<uint8_t>() & 1)
                plot_surface(r, it);
            else
                plot_mesh(r, it);
        }
        ImPlot3D::EndPlot();
    }
    ImPlot3D::PopColormap();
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
