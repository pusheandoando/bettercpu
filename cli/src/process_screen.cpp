// cli/src/process_screen.cpp
#include "process_screen.hpp"
#include "key_hints.hpp"
#include "process_table.hpp"
#include "value_format.hpp"

#include "bettercpu/colors.hpp"

#include <utility>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kMinimumRows = 12;
constexpr int kMinimumColumns = 60;
constexpr size_t kFooterRows = 1;





std::string info_line(const ProcessListModel& model, const SystemSummary& summary, int columns) {
    std::string text = " " + format_process_count(model.process_count());

    if (!model.filter().empty()) {
        text = " " + std::to_string(model.rows().size()) + " of " + format_process_count(model.process_count());
        text += " match \"" + model.filter() + "\"";
    }

    text += "   load";

    for (double load : summary.load_average) {
        text += " " + format_load(load);
    }

    text += "   sorted by ";
    text += sort_column_label(model.sort_column());


    return CLR_DIM + fit(text, columns) + CLR_RESET;
}


std::string search_line(const std::string& filter, int columns) {
    std::string prompt = " Search: " + filter + "_   ";
    int hint_width = columns - static_cast<int>(prompt.size());


    return CLR_BOLD + prompt + CLR_RESET + hint_line({{"Enter", "keep"}, {"Esc", "clear"}}, hint_width);
}


std::string status_line(const StatusMessage& status, int columns) {
    std::string color = CLR_LGREEN;

    if (status.is_error) {
        color = CLR_LRED;
    }


    return color + fit(" " + status.text, columns) + CLR_RESET;
}


std::string footer_line(const ProcessListModel& model, const ScreenState& state, int columns) {
    if (state.mode == InputMode::Search) {
        return search_line(model.filter(), columns);
    }

    if (!state.status.text.empty()) {
        return status_line(state.status, columns);
    }

    std::vector<KeyHint> hints{{"Enter", "actions"}, {"/", "search"}, {"q", "quit"}, {"Tab", "sort"}, {"r", "reverse"}, {"w", "wrap"}};

    if (!model.filter().empty()) {
        hints.insert(hints.begin(), KeyHint{"Esc", "clear filter"});
    }


    return hint_line(hints, columns);
}


std::vector<std::string> build_list_screen(const ProcessListModel& model, ScreenState& state, TerminalSize size) {
    std::vector<std::string> lines = build_system_header(state.summary, size.columns);
    lines.push_back(info_line(model, state.summary, size.columns));
    lines.emplace_back();

    TableLayout layout = table_layout(size.columns, state.wraps_commands);

    for (auto& line : table_header(layout, model.sort_column(), model.sort_order())) {
        lines.push_back(std::move(line));
    }

    size_t screen_rows = static_cast<size_t>(size.rows);
    size_t page_lines = screen_rows - lines.size() - kFooterRows;
    state.first_row = first_visible_row(model.rows(), model.focused_index(), state.first_row, page_lines, layout);
    TableBody body = table_body(model.rows(), model.focused_index(), state.first_row, page_lines, layout);
    state.rows_on_page = body.row_count;

    for (auto& line : body.lines) {
        lines.push_back(std::move(line));
    }

    if (model.rows().empty()) {
        lines.push_back(CLR_DIM " no matching processes" CLR_RESET);
    }

    lines.resize(screen_rows - kFooterRows);
    lines.push_back(footer_line(model, state, size.columns));


    return lines;
}
}


std::vector<std::string> build_screen(const ProcessListModel& model, ScreenState& state, TerminalSize size) {
    if (size.rows < kMinimumRows || size.columns < kMinimumColumns) {
        std::string warning = fit("Terminal too small", size.columns);

        return {warning};
    }

    if (state.mode == InputMode::Details && state.details.has_value()) {
        return build_details_screen(model, state.details.value(), size);
    }


    return build_list_screen(model, state, size);
}
}