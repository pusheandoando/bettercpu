// core/include/bettercpu/text_table.hpp
#pragma once

#include <string>
#include <vector>





namespace bettercpu {
enum class ColumnAlignment {
    Left,
    Right,
};


struct TableCell {
    std::string text;
    std::string color;
};


struct TableColumn {
    std::string header;
    ColumnAlignment alignment;
    size_t left_gap;
};


class TextTable {
public:
    explicit TextTable(std::vector<TableColumn> columns);
    void add_row(std::vector<TableCell> cells);
    void add_separator_row();
    void add_blank_row();
    std::vector<std::string> render() const;

private:
    enum class RowKind {
        Data,
        Separator,
        Blank,
    };

    struct TableRow {
        RowKind kind;
        std::vector<TableCell> cells;
    };
    
    bool has_headers() const;
    std::vector<size_t> compute_column_widths() const;
    std::string render_data_row(const TableRow& row, const std::vector<size_t>& widths) const;
    std::string render_header_row(const std::vector<size_t>& widths) const;
    std::string render_separator_row(const std::vector<size_t>& widths) const;
    std::vector<TableColumn> columns_;
    std::vector<TableRow> rows_;
};
}