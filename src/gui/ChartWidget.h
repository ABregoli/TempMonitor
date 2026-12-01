// Grafico temporale delle temperature (disegno diretto FLTK, con cursore e legenda)
#pragma once

#include "core/Types.h"

#include <FL/Fl_Widget.H>

#include <string>
#include <vector>

class ChartWidget : public Fl_Widget {
public:
    struct Series {
        std::string label;
        Fl_Color color;
        std::vector<tmon::Sample> data;
    };
    struct Threshold {
        double value;
        Fl_Color color;
        std::string label;
    };

    ChartWidget(int X, int Y, int W, int H, const char* L = nullptr);

    void setData(std::vector<Series> series, tmon::TimeMs from, tmon::TimeMs to, int sampleIntervalMs);
    void setThresholds(std::vector<Threshold> t) { thresholds_ = std::move(t); }

    static Fl_Color seriesColor(int index);

protected:
    void draw() override;
    int handle(int event) override;

private:
    void drawSeries(const Series& s, int px, int py, int pw, int ph, double y0, double y1);
    std::vector<Series> series_;
    std::vector<Threshold> thresholds_;
    tmon::TimeMs from_ = 0, to_ = 1;
    int gapMs_ = 5000;
    int mouseX_ = -1;
};
