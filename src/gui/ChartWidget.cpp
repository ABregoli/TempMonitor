#include "ChartWidget.h"

#include "core/TimeUtil.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
const int ML = 58, MR = 14, MT = 12, MB = 30;  // margini area grafico

double niceStep(double range, int targetTicks)
{
    double raw = range / std::max(1, targetTicks);
    double mag = std::pow(10.0, std::floor(std::log10(raw)));
    double n = raw / mag;
    double step = n < 1.5 ? 1 : n < 3 ? 2 : n < 7 ? 5 : 10;
    return step * mag;
}
}  // namespace

Fl_Color ChartWidget::seriesColor(int i)
{
    static const unsigned char pal[][3] = {
        {31, 119, 180}, {214, 39, 40},  {44, 160, 44},  {255, 127, 14}, {148, 103, 189}, {140, 86, 75},
        {227, 119, 194}, {23, 190, 207}, {188, 189, 34}, {90, 90, 90},   {0, 70, 140},    {160, 0, 80},
    };
    const int n = int(sizeof pal / sizeof pal[0]);
    const unsigned char* c = pal[((i % n) + n) % n];
    return fl_rgb_color(c[0], c[1], c[2]);
}

ChartWidget::ChartWidget(int X, int Y, int W, int H, const char* L) : Fl_Widget(X, Y, W, H, L)
{
    box(FL_DOWN_BOX);
    color(FL_WHITE);
}

void ChartWidget::setData(std::vector<Series> series, tmon::TimeMs from, tmon::TimeMs to, int sampleIntervalMs)
{
    series_ = std::move(series);
    from_ = from;
    to_ = std::max(to, from + 1000);
    gapMs_ = std::max(3000, sampleIntervalMs * 3);  // buco nei dati oltre 3 intervalli
    redraw();
}

void ChartWidget::draw()
{
    draw_box();
    int bx = x() + Fl::box_dx(box()), by = y() + Fl::box_dy(box());
    int bw = w() - Fl::box_dw(box()), bh = h() - Fl::box_dh(box());
    fl_push_clip(bx, by, bw, bh);

    int px = bx + ML, py = by + MT, pw = bw - ML - MR, ph = bh - MT - MB;
    if (pw < 50 || ph < 50) {
        fl_pop_clip();
        return;
    }

    // scala Y automatica
    double y0 = 1e9, y1 = -1e9;
    for (const auto& s : series_)
        for (const auto& p : s.data) {
            if (p.t < from_) continue;
            y0 = std::min(y0, double(p.v));
            y1 = std::max(y1, double(p.v));
        }
    for (const auto& t : thresholds_) {
        y0 = std::min(y0, t.value);
        y1 = std::max(y1, t.value);
    }
    if (y0 > y1) {
        y0 = 20;
        y1 = 80;
    }
    if (y1 - y0 < 4) {
        double c = (y0 + y1) / 2;
        y0 = c - 2;
        y1 = c + 2;
    }
    double pad = (y1 - y0) * 0.08;
    y0 -= pad;
    y1 += pad;
    double ystep = niceStep(y1 - y0, std::max(2, ph / 45));
    y0 = std::floor(y0 / ystep) * ystep;
    y1 = std::ceil(y1 / ystep) * ystep;

    auto ty = [&](double v) { return py + ph - int((v - y0) / (y1 - y0) * ph + 0.5); };
    auto tx = [&](tmon::TimeMs t) { return px + int(double(t - from_) / double(to_ - from_) * pw + 0.5); };

    // griglia Y
    fl_font(FL_HELVETICA, 11);
    char buf[64];
    for (double v = y0; v <= y1 + ystep * 0.01; v += ystep) {
        int yy = ty(v);
        fl_color(fl_rgb_color(228, 228, 228));
        fl_line(px, yy, px + pw, yy);
        fl_color(FL_DARK3);
        std::snprintf(buf, sizeof buf, ystep < 1 ? "%.1f°" : "%.0f°", v);
        fl_draw(buf, bx + 2, yy - 8, ML - 6, 16, FL_ALIGN_RIGHT);
    }

    // griglia X: passo scelto per avere ~ un'etichetta ogni 90 px
    static const int steps[] = {1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 21600, 43200};
    double spanS = double(to_ - from_) / 1000.0;
    int xstep = steps[sizeof steps / sizeof steps[0] - 1];
    for (int s : steps)
        if (spanS / s <= std::max(2, pw / 90)) {
            xstep = s;
            break;
        }
    tmon::TimeMs stepMs = tmon::TimeMs(xstep) * 1000;
    // allineamento all'ora locale
    std::tm lt = tmon::toLocalTm(from_);
    tmon::TimeMs localOffset = (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec) * 1000LL - ((from_ / 1000) % 86400) * 1000;
    tmon::TimeMs first = ((from_ + localOffset) / stepMs + 1) * stepMs - localOffset;
    for (tmon::TimeMs t = first; t <= to_; t += stepMs) {
        int xx = tx(t);
        fl_color(fl_rgb_color(228, 228, 228));
        fl_line(xx, py, xx, py + ph);
        fl_color(FL_DARK3);
        std::string lab = tmon::formatTimeOfDay(t, xstep < 60);
        fl_draw(lab.c_str(), xx - 40, py + ph + 4, 80, 14, FL_ALIGN_CENTER);
    }
    fl_color(FL_DARK3);
    fl_rect(px, py, pw + 1, ph + 1);

    // soglie dei trigger
    for (const auto& t : thresholds_) {
        int yy = ty(t.value);
        fl_color(t.color);
        fl_line_style(FL_DASH, 1);
        fl_line(px, yy, px + pw, yy);
        fl_line_style(0);
        fl_draw(t.label.c_str(), px + 4, yy - 14, pw - 8, 13, FL_ALIGN_RIGHT);
    }

    fl_push_clip(px, py, pw + 1, ph + 1);
    for (const auto& s : series_) drawSeries(s, px, py, pw, ph, y0, y1);
    fl_pop_clip();

    // legenda
    int lx = px + 8, ly = py + 6;
    fl_font(FL_HELVETICA, 12);
    for (const auto& s : series_) {
        std::string lab = s.label;
        if (!s.data.empty()) {
            std::snprintf(buf, sizeof buf, "  %.1f °C", s.data.back().v);
            lab += buf;
        }
        int lw = int(fl_width(lab.c_str())) + 22;
        if (lx + lw > px + pw) {
            lx = px + 8;
            ly += 16;
        }
        fl_color(fl_rgb_color(255, 255, 255));
        fl_rectf(lx - 2, ly - 1, lw, 15);
        fl_color(s.color);
        fl_rectf(lx, ly + 4, 12, 5);
        fl_color(FL_BLACK);
        fl_draw(lab.c_str(), lx + 16, ly + 11);
        lx += lw + 6;
    }

    if (series_.empty()) {
        fl_color(FL_DARK3);
        fl_font(FL_HELVETICA, 14);
        fl_draw("Seleziona i sensori nella colonna \"Grafico\" della scheda Sensori", px, py, pw, ph, FL_ALIGN_CENTER);
    }

    // cursore con valori
    if (mouseX_ >= px && mouseX_ <= px + pw && !series_.empty()) {
        tmon::TimeMs t = from_ + tmon::TimeMs(double(mouseX_ - px) / pw * double(to_ - from_));
        fl_color(FL_DARK2);
        fl_line_style(FL_DOT, 1);
        fl_line(mouseX_, py, mouseX_, py + ph);
        fl_line_style(0);

        std::vector<std::string> lines;
        lines.push_back(tmon::formatDateTime(t, false));
        std::vector<Fl_Color> cols = {FL_BLACK};
        for (const auto& s : series_) {
            auto it = std::lower_bound(s.data.begin(), s.data.end(), t,
                                       [](const tmon::Sample& a, tmon::TimeMs tt) { return a.t < tt; });
            const tmon::Sample* best = nullptr;
            if (it != s.data.end()) best = &*it;
            if (it != s.data.begin() && (!best || t - (it - 1)->t < best->t - t)) best = &*(it - 1);
            if (!best || std::llabs(best->t - t) > gapMs_) continue;
            std::snprintf(buf, sizeof buf, "%.1f °C  %s", best->v, s.label.c_str());
            lines.push_back(buf);
            cols.push_back(s.color);
        }
        fl_font(FL_HELVETICA, 12);
        int tw = 0;
        for (const auto& l : lines) tw = std::max(tw, int(fl_width(l.c_str())));
        int boxW = tw + 12, boxH = int(lines.size()) * 15 + 8;
        int bxp = mouseX_ + 12;
        if (bxp + boxW > px + pw) bxp = mouseX_ - 12 - boxW;
        int byp = py + ph - boxH - 6;
        fl_color(fl_rgb_color(255, 255, 230));
        fl_rectf(bxp, byp, boxW, boxH);
        fl_color(FL_DARK3);
        fl_rect(bxp, byp, boxW, boxH);
        for (size_t i = 0; i < lines.size(); ++i) {
            fl_color(cols[i]);
            fl_draw(lines[i].c_str(), bxp + 6, byp + 16 + int(i) * 15);
        }
    }
    fl_pop_clip();
}

void ChartWidget::drawSeries(const Series& s, int px, int py, int pw, int ph, double y0, double y1)
{
    if (s.data.empty()) return;
    auto ty = [&](double v) { return py + ph - int((v - y0) / (y1 - y0) * ph + 0.5); };
    auto tx = [&](tmon::TimeMs t) { return px + int(double(t - from_) / double(to_ - from_) * pw + 0.5); };

    fl_color(s.color);
    fl_line_style(FL_SOLID, 2);
    // riduzione per colonna di pixel: min/max per non disegnare migliaia di punti sovrapposti
    int curX = -100000, lastX = 0, lastY = 0;
    double mn = 0, mx = 0;
    bool havePrev = false;
    tmon::TimeMs prevT = 0;
    auto flush = [&]() {
        if (curX == -100000) return;
        int ya = ty(mn), yb = ty(mx);
        if (havePrev) fl_line(lastX, lastY, curX, ya);
        if (ya != yb) fl_line(curX, ya, curX, yb);
        lastX = curX;
        lastY = yb;
        havePrev = true;
    };
    for (const auto& p : s.data) {
        if (p.t < from_ - gapMs_) continue;
        int xx = tx(p.t);
        if (prevT && p.t - prevT > gapMs_) {  // dati mancanti: interrompe la linea
            flush();
            havePrev = false;
            curX = -100000;
        }
        if (xx != curX) {
            flush();
            curX = xx;
            mn = mx = p.v;
        } else {
            mn = std::min(mn, double(p.v));
            mx = std::max(mx, double(p.v));
        }
        prevT = p.t;
    }
    flush();
    if (s.data.size() == 1) fl_pie(lastX - 3, lastY - 3, 6, 6, 0, 360);
    fl_line_style(0);
}

int ChartWidget::handle(int event)
{
    switch (event) {
    case FL_ENTER: return 1;
    case FL_MOVE:
        mouseX_ = Fl::event_x();
        redraw();
        return 1;
    case FL_LEAVE:
        mouseX_ = -1;
        redraw();
        return 1;
    default: return Fl_Widget::handle(event);
    }
}
