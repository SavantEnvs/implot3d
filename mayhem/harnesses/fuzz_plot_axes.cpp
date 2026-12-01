// fuzz_plot_axes: the axis/colormap/style side of the API — custom ticks (values + labels), tick ranges,
// log/symlog scales, limit and zoom constraints, axis flags/labels, legend location/flags, a
// user-registered colormap (AddColormap/PushColormap/SampleColormap/GetColormapColor), style var/color
// pushes, and the projection utilities PlotToPixels/PixelsToPlotRay/PixelsToPlotPlane on fuzzed
// points, over 1-3 headless frames. See fuzz_common.h for the context/state model.
#include "fuzz_common.h"

static void setup_axes(FuzzReader& r, std::vector<std::string>& label_store) {
    for (int a = 0; a < ImAxis3D_COUNT; a++) {
        uint8_t m = r.get<uint8_t>();
        if (m & 1) {
            std::string lbl = r.str(16);
            label_store.push_back(lbl);
            ImPlot3D::SetupAxis(a, label_store.back().c_str(), r.get<uint16_t>() & 0x1ff);
        }
        if (m & 2) ImPlot3D::SetupAxisLimits(a, r.fin(), r.fin(), (m & 4) ? ImPlot3DCond_Always : ImPlot3DCond_Once);
        if (m & 8) ImPlot3D::SetupAxisScale(a, r.get<uint8_t>() % 3);
        if (m & 16) ImPlot3D::SetupAxisLimitsConstraints(a, r.fin(), r.fin());
        if (m & 32) ImPlot3D::SetupAxisZoomConstraints(a, r.fin(), r.fin());
        if (m & 64) {
            int n = r.get<uint8_t>() % 17;
            bool with_labels = (r.get<uint8_t>() & 1) && n >= 2;  // contract: labels need n_ticks >= 2
            std::vector<std::string> strs;
            std::vector<const char*> labels;
            if (with_labels) {
                strs.reserve(n);
                for (int i = 0; i < n; i++) strs.push_back(r.str(12));
                for (int i = 0; i < n; i++) labels.push_back(strs[i].c_str());
            }
            bool keep = (r.get<uint8_t>() & 1) != 0;
            if (m & 128) {
                double lo = r.fin(), hi = r.fin();
                ImPlot3D::SetupAxisTicks(a, lo, hi, n, with_labels ? labels.data() : nullptr, keep);
            } else {
                std::vector<double> vals(n ? n : 1);
                for (int i = 0; i < n; i++) vals[i] = r.fin();
                ImPlot3D::SetupAxisTicks(a, vals.data(), n, with_labels ? labels.data() : nullptr, keep);
            }
        }
    }
}

static void frame(FuzzReader& r, int cmap) {
    fuzz_new_frame(r);
    uint8_t st = r.get<uint8_t>();
    int pushed_vars = 0, pushed_cols = 0;
    if (st & 1) { ImPlot3D::PushStyleVar(ImPlot3DStyleVar_LineWeight, (float)r.get<uint8_t>() / 16.0f); pushed_vars++; }
    if (st & 2) { ImPlot3D::PushStyleVar(ImPlot3DStyleVar_Marker, (int)(r.get<uint8_t>() % (ImPlot3DMarker_COUNT + 2)) - 2); pushed_vars++; }
    if (st & 4) { ImPlot3D::PushStyleVar(ImPlot3DStyleVar_ViewScaleFactor, (float)r.get<uint8_t>() / 64.0f); pushed_vars++; }
    if (st & 8) { ImPlot3D::PushStyleVar(ImPlot3DStyleVar_LegendSpacing, ImVec2((float)r.get<int8_t>(), (float)r.get<int8_t>())); pushed_vars++; }
    if (st & 16) { ImPlot3D::PushStyleColor(r.get<uint8_t>() % ImPlot3DCol_COUNT, (ImU32)r.get<uint32_t>()); pushed_cols++; }
    bool use_cmap = (st & 32) != 0;
    if (use_cmap) ImPlot3D::PushColormap(cmap);
    uint16_t pf = r.get<uint16_t>() & 0x3ff;
    std::vector<std::string> label_store;
    label_store.reserve(ImAxis3D_COUNT);
    if (ImPlot3D::BeginPlot("plot", ImVec2(-1, 0), pf)) {
        setup_axes(r, label_store);
        uint8_t s = r.get<uint8_t>();
        if (s & 1) ImPlot3D::SetupLegend(r.get<uint8_t>() & 0xf, r.get<uint8_t>() & 0x7);
        if (s & 2) ImPlot3D::SetupBoxRotation(r.fin(), r.fin(), (s & 4) != 0, ImPlot3DCond_Always);
        if (s & 8) ImPlot3D::SetupBoxInitialRotation(r.fin(), r.fin());
        int count = r.get<uint8_t>() % 33;
        std::vector<double> xs(count), ys(count), zs(count);
        for (int i = 0; i < count; i++) { xs[i] = r.val(); ys[i] = r.val(); zs[i] = r.val(); }
        int nitems = 1 + r.get<uint8_t>() % 3;
        for (int i = 0; i < nitems; i++) {
            char lbl[16];
            snprintf(lbl, sizeof(lbl), "l%d", i);
            ImPlot3DSpec spec;
            spec.Offset = r.get<int32_t>();
            spec.Flags = r.get<uint16_t>();
            if (r.get<uint8_t>() & 1) spec.LineColor = ImPlot3D::NextColormapColor();
            ImPlot3D::PlotLine(lbl, xs.data(), ys.data(), zs.data(), count, spec);
        }
        int probes = r.get<uint8_t>() % 4;
        for (int i = 0; i < probes; i++) {
            ImVec2 p = ImPlot3D::PlotToPixels(r.fin(), r.fin(), r.fin());
            (void)p;
            ImVec2 pix(tof(r.fin()), tof(r.fin()));
            ImPlot3DRay ray = ImPlot3D::PixelsToPlotRay(pix);
            (void)ray;
            ImPlot3DPoint q = ImPlot3D::PixelsToPlotPlane(pix, r.get<uint8_t>() % ImPlane3D_COUNT, (r.get<uint8_t>() & 1) != 0);
            (void)q;
        }
        ImPlot3D::EndPlot();
    }
    if (use_cmap) ImPlot3D::PopColormap();
    ImPlot3D::PopStyleColor(pushed_cols);
    ImPlot3D::PopStyleVar(pushed_vars);
    fuzz_end_frame();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzz_begin_context();
    FuzzReader r{data, size};
    // A user colormap (contract: size > 1, name unique — "fuzz" is not a built-in name).
    int csize = 2 + r.get<uint8_t>() % 15;
    std::vector<ImU32> cols(csize);
    for (auto& c : cols) c = r.get<uint32_t>();
    bool qual = (r.get<uint8_t>() & 1) != 0;
    int cmap = ImPlot3D::AddColormap("fuzz", cols.data(), csize, qual);
    // Colormap queries on fuzzed positions.
    for (int i = 0; i < 4; i++) {
        ImVec4 c = ImPlot3D::SampleColormap((float)r.get<uint16_t>() / 65535.0f, cmap);  // contract: t in [0,1]
        ImVec4 d = ImPlot3D::GetColormapColor((int)r.get<uint8_t>(), cmap);
        (void)c;
        (void)d;
    }
    int frames = 1 + (r.get<uint8_t>() % 3);
    for (int f = 0; f < frames; f++) frame(r, cmap);
    fuzz_end_context();
    return 0;
}
