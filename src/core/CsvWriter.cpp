#include "CsvWriter.h"

#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace tmon {

std::string csvNumber(double v, const CsvFormat& fmt)
{
    char buf[64];
    int prec = fmt.precision < 0 ? 0 : (fmt.precision > 6 ? 6 : fmt.precision);
    std::snprintf(buf, sizeof buf, "%.*f", prec, v);
    std::string s(buf);
    // snprintf dipende dal locale C: normalizza qualunque separatore decimale
    for (char& c : s)
        if (c == '.' || c == ',') c = fmt.decimal;
    return s;
}

std::string csvEscape(const std::string& s, char separator)
{
    bool quote = s.find(separator) != std::string::npos || s.find('"') != std::string::npos ||
                 s.find('\n') != std::string::npos || s.find('\r') != std::string::npos;
    if (!quote) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
    return out;
}

bool CsvWriter::open(const std::string& utf8Path, const CsvFormat& fmt, bool append, std::string* err)
{
    close();
    fmt_ = fmt;
    rows_ = 0;
    try {
        fs::path p = fs::u8path(utf8Path);
        if (p.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(p.parent_path(), ec);
        }
        std::error_code ec;
        bool exists = fs::exists(p, ec) && fs::file_size(p, ec) > 0;
        newFile_ = !(append && exists);
        out_.open(p, std::ios::out | std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        if (!out_.is_open()) {
            if (err) *err = "impossibile aprire " + utf8Path;
            return false;
        }
        if (newFile_) out_ << "\xEF\xBB\xBF";  // BOM UTF-8: Excel riconosce il simbolo °
        path_ = utf8Path;
        return true;
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    }
}

void CsvWriter::close()
{
    if (out_.is_open()) {
        out_.flush();
        out_.close();
    }
}

void CsvWriter::writeRow(const std::vector<std::string>& cells)
{
    if (!out_.is_open()) return;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i) out_ << fmt_.separator;
        out_ << csvEscape(cells[i], fmt_.separator);
    }
    out_ << "\r\n";
    out_.flush();  // in caso di crash/spegnimento i dati restano su disco
    ++rows_;
}

}  // namespace tmon
