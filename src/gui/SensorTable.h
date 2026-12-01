// Tabella dei sensori rilevati con spunte "Grafico" e "Log"
#pragma once

#include "core/Types.h"

#include <FL/Fl_Table_Row.H>

#include <functional>
#include <set>
#include <string>
#include <vector>

class SensorTable : public Fl_Table_Row {
public:
    enum Col { C_CHART = 0, C_LOG, C_GROUP, C_NAME, C_VALUE, C_MIN, C_MAX, C_AVG, C_SOURCE, C_COUNT };

    SensorTable(int X, int Y, int W, int H);

    void setData(const std::vector<tmon::SensorState>& s);
    const std::vector<tmon::SensorState>& data() const { return rows_; }

    std::set<std::string> chartIds;
    std::set<std::string> logIds;
    std::function<void()> onSelectionChanged;

    void setAll(bool chart, bool on);

protected:
    void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override;
    int handle(int event) override;

private:
    void drawCheck(int X, int Y, int W, int H, bool on, Fl_Color color);
    std::vector<tmon::SensorState> rows_;
};
