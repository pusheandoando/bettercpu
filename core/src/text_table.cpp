// core/src/text_table.cpp
#include "bettercpu/text_table.hpp"
#include "bettercpu/colors.hpp"

#include <algorithm>





namespace bettercpu {
namespace {
std::string pad_to_width(const std::string& text, size_t width, ColumnAlignment alignment) {
    if (text.size() >= width) {
        return text;
    }

    std::string padding(width - text.size(), ' ');

    if (alignment == ColumnAlignment::Right) {
        return padding + text;
    }


    return text + padding;
}
}


TextTable::TextTable(std::vector<TableColumn> columns): columns_(std::move(columns)) {}


void TextTable::add_row(std::vector<TableCell> cells) {
    TableRow row{};
    row.kind = RowKind::Data;
    row.cells = std::move(cells);
    rows_.push_back(std::move(row));
}


void TextTable::add_separator_row() {
    TableRow row{};
    row.kind = RowKind::Separator;
    rows_.push_back(std::move(row));
}


void TextTable::add_blank_row() {
    TableRow row{};
    row.kind = RowKind::Blank;
    rows_.push_back(std::move(row));
}


bool TextTable::has_headers() const {
    for (const auto& column : columns_) {
        if (!column.header.empty()) {
            return true;
        }
    }


    return false;
}


std::vector<size_t> TextTable::compute_column_widths() const {
    std::vector<size_t> widths(columns_.size(), 0);

    for (size_t column_index = 0; column_index < columns_.size(); column_index++) {
        widths[column_index] = columns_[column_index].header.size();
    }

    for (const auto& row : rows_) {
        if (row.kind != RowKind::Data) {
            continue;
        }

        for (size_t column_index = 0; column_index < row.cells.size() && column_index < widths.size(); column_index++) {
            widths[column_index] = std::max(widths[column_index], row.cells[column_index].text.size());
        }
    }


    return widths;
}


std::string TextTable::render_data_row(const TableRow& row, const std::vector<size_t>& widths) const {
    std::string line;

    for (size_t column_index = 0; column_index < columns_.size(); column_index++) {
        const TableColumn& column = columns_[column_index];
        std::string text;
        std::string color;

        if (column_index < row.cells.size()) {
            text = row.cells[column_index].text;
            color = row.cells[column_index].color;
        }

        bool is_last_column = column_index + 1 == columns_.size();
        bool needs_padding = !is_last_column || column.alignment == ColumnAlignment::Right;
        std::string padded = text;

        if (needs_padding) {
            padded = pad_to_width(text, widths[column_index], column.alignment);
        }

        line += std::string(column.left_gap, ' ');

        if (color.empty()) {
            line += padded;
        } else {
            line += color + padded + CLR_RESET;
        }
    }


    return line;
}


std::string TextTable::render_header_row(const std::vector<size_t>& widths) const {
    std::string line;

    for (size_t column_index = 0; column_index < columns_.size(); column_index++) {
        const TableColumn& column = columns_[column_index];
        bool is_last_column = column_index + 1 == columns_.size();
        bool needs_padding = !is_last_column || column.alignment == ColumnAlignment::Right;
        std::string padded = column.header;

        if (needs_padding) {
            padded = pad_to_width(column.header, widths[column_index], column.alignment);
        }

        line += std::string(column.left_gap, ' ');
        line += std::string(CLR_LWHITE) + padded + CLR_RESET;
    }


    return line;
}


std::string TextTable::render_separator_row(const std::vector<size_t>& widths) const {
    std::string line;

    for (size_t column_index = 0; column_index < columns_.size(); column_index++) {
        line += std::string(columns_[column_index].left_gap, ' ');
        line += std::string(widths[column_index], '-');
    }


    return line;
}


std::vector<std::string> TextTable::render() const {
    std::vector<size_t> widths = compute_column_widths();
    std::vector<std::string> lines;

    if (has_headers()) {
        std::string header_line = render_header_row(widths);
        std::string separator_line = render_separator_row(widths);
        lines.push_back(std::move(header_line));
        lines.push_back(std::move(separator_line));
    }

    for (const auto& row : rows_) {
        std::string line;

        switch (row.kind) {
            case RowKind::Data:
                line = render_data_row(row, widths);
                break;
            case RowKind::Separator:
                line = render_separator_row(widths);
                break;
            case RowKind::Blank:
            default:
                break;
        }

        lines.push_back(std::move(line));
    }


    return lines;
}
}