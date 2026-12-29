// cli/src/terminal_session.hpp
#pragma once

#include <string>
#include <vector>
#include <termios.h>





namespace bettercpu::cli {
struct TerminalSize {
    int rows;
    int columns;
};


// Owns raw mode and the alternate screen so every exit path gives the shell back untouched
class TerminalSession {
public:
    TerminalSession();
    ~TerminalSession();
    TerminalSession(const TerminalSession&) = delete;
    TerminalSession& operator=(const TerminalSession&) = delete;
    bool is_active() const;
    bool quit_requested() const;
    TerminalSize size() const;
    void draw(const std::vector<std::string>& lines);

private:
    struct termios original_attributes_;
    bool active_;
    std::vector<std::string> previous_lines_;
};
}