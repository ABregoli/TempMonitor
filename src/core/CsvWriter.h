// Scrittura file CSV (UTF-8 con BOM, compatibile con Excel)
#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace tmon {

struct CsvFormat {
    char separator = ';';  // ';' e ',' decimale = formato Excel italiano
    char decimal = ',';
    int precision = 2;
};

std::string csvNumber(double v, const CsvFormat& fmt);
std::string csvEscape(const std::string& s, char separator);

class CsvWriter {
public:
    CsvWriter() = default;
    ~CsvWriter() { close(); }
    CsvWriter(const CsvWriter&) = delete;
    CsvWriter& operator=(const CsvWriter&) = delete;

    // Apre (o crea) il file; il percorso è UTF-8. Crea le cartelle mancanti.
    bool open(const std::string& utf8Path, const CsvFormat& fmt, bool append, std::string* err = nullptr);
    void close();
    bool isOpen() const { return out_.is_open(); }
    bool isNewFile() const { return newFile_; }  // true se il file era vuoto: scrivere l'intestazione

    void writeRow(const std::vector<std::string>& cells);
    std::string number(double v) const { return csvNumber(v, fmt_); }

    const std::string& path() const { return path_; }
    std::uint64_t rows() const { return rows_; }
    const CsvFormat& format() const { return fmt_; }

private:
    std::ofstream out_;
    CsvFormat fmt_;
    std::string path_;
    std::uint64_t rows_ = 0;
    bool newFile_ = false;
};

}  // namespace tmon
