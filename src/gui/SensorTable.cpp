#include "SensorTable.h"

#include "ChartWidget.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <cstdio>

static const char* kHeaders[SensorTable::C_COUNT] = {"Grafico", "Log",  "Componente", "Sensore", "Attuale",
                                                     "Min",     "Max",  "Media",      "Sorgente"};
static const int kWidths[SensorTable::C_COUNT] = {60, 40, 230, 220, 80, 70, 70, 70, 150};

SensorTable::SensorTable(int X, int Y, int W, int H) : Fl_Table_Row(X, Y, W, H)
{
    cols(C_COUNT);
    col_header(1);
    col_header_height(24);
    col_resize(1);
    row_header(0);
    row_height_all(22);
    type(SELECT_SINGLE);
    for (int c = 0; c < C_COUNT; ++c) col_width(c, kWidths[c]);
    end();
}

void SensorTable::setData(const std::vector<tmon::SensorState>& s)
{
    rows_ = s;
    if (rows() != int(rows_.size())) rows(int(rows_.size()));
    redraw();
}

void SensorTable::setAll(bool chart, bool on)
{
    auto& set = chart ? chartIds : logIds;
    set.clear();
    if (on)
        for (const auto& r : rows_) set.insert(r.info.id);
    redraw();
    if (onSelectionChanged) onSelectionChanged();
}

void SensorTable::drawCheck(int X, int Y, int W, int H, bool on, Fl_Color color)
{
    int s = 14;
    int cx = X + (W - s) / 2, cy = Y + (H - s) / 2;
    fl_draw_box(FL_DOWN_BOX, cx, cy, s, s, FL_BACKGROUND2_COLOR);
    if (on) {
        fl_color(color);
        fl_line_style(FL_SOLID, 2);
        fl_line(cx + 3, cy + 7, cx + 6, cy + 10);
        fl_line(cx + 6, cy + 10, cx + 11, cy + 3);
        fl_line_style(0);
    }
}

void SensorTable::draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H)
{
    switch (context) {
    case CONTEXT_STARTPAGE: fl_font(FL_HELVETICA, 13); return;

    case CONTEXT_COL_HEADER:
        fl_push_clip(X, Y, W, H);
        fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, col_header_color());
        fl_color(FL_FOREGROUND_COLOR);
        fl_font(FL_HELVETICA_BOLD, 13);
        fl_draw(kHeaders[C], X + 4, Y, W - 8, H, FL_ALIGN_CENTER);
        fl_font(FL_HELVETICA, 13);
        fl_pop_clip();
        return;

    case CONTEXT_CELL: {
        if (R < 0 || R >= int(rows_.size())) return;
        const auto& s = rows_[R];
        fl_push_clip(X, Y, W, H);
        Fl_Color bg = row_selected(R) ? selection_color() : ((R & 1) ? fl_rgb_color(245, 247, 250) : FL_WHITE);
        fl_color(bg);
        fl_rectf(X, Y, W, H);

        char buf[64] = "";
        Fl_Align al = FL_ALIGN_LEFT;
        Fl_Color fg = row_selected(R) ? fl_contrast(FL_BLACK, bg) : FL_BLACK;
        switch (C) {
        case C_CHART: {
            // pallino col colore della serie nel grafico
            bool on = chartIds.count(s.info.id) > 0;
            drawCheck(X, Y, W, H, on, ChartWidget::seriesColor(R));
            break;
        }
        case C_LOG: drawCheck(X, Y, W, H, logIds.count(s.info.id) > 0, FL_DARK_GREEN); break;
        case C_GROUP: fl_color(fg); fl_draw(s.info.group.c_str(), X + 4, Y, W - 8, H, FL_ALIGN_LEFT); break;
        case C_NAME: fl_color(fg); fl_draw(s.info.name.c_str(), X + 4, Y, W - 8, H, FL_ALIGN_LEFT); break;
        case C_SOURCE: fl_color(fg); fl_draw(s.info.source.c_str(), X + 4, Y, W - 8, H, FL_ALIGN_LEFT); break;
        default: {
            double v = 0;
            bool ok = s.count > 0;
            if (C == C_VALUE) {
                v = s.value;
                ok = s.valid;
            } else if (C == C_MIN) v = s.minV;
            else if (C == C_MAX) v = s.maxV;
            else if (C == C_AVG) v = s.avg();
            if (ok) std::snprintf(buf, sizeof buf, "%.1f °C", v);
            else std::snprintf(buf, sizeof buf, "--");
            al = FL_ALIGN_RIGHT;
            if (C == C_VALUE && ok) {
                // colore indicativo
                if (v >= 85) fg = FL_RED;
                else if (v >= 70) fg = fl_rgb_color(200, 110, 0);
                fl_font(FL_HELVETICA_BOLD, 13);
            }
            fl_color(fg);
            fl_draw(buf, X + 4, Y, W - 8, H, al);
            fl_font(FL_HELVETICA, 13);
        }
        }
        fl_color(FL_LIGHT2);
        fl_line(X, Y + H - 1, X + W, Y + H - 1);
        fl_pop_clip();
        return;
    }
    default: return;
    }
}

int SensorTable::handle(int event)
{
    if (event == FL_PUSH && Fl::event_button() == FL_LEFT_MOUSE) {
        int R = -1, C = -1;
        ResizeFlag rf = RESIZE_NONE;
        TableContext ctx = cursor2rowcol(R, C, rf);
        if (ctx == CONTEXT_CELL && (C == C_CHART || C == C_LOG) && R >= 0 && R < int(rows_.size())) {
            auto& set = (C == C_CHART) ? chartIds : logIds;
            const std::string& id = rows_[R].info.id;
            if (set.count(id)) set.erase(id);
            else set.insert(id);
            redraw();
            if (onSelectionChanged) onSelectionChanged();
            return 1;
        }
    }
    return Fl_Table_Row::handle(event);
}
