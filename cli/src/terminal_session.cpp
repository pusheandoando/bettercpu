// cli/src/terminal_session.cpp
#include "terminal_session.hpp"

#include <csignal>
#include <cstring>
#include <unistd.h>
#include <sys/ioctl.h>





namespace bettercpu::cli {
namespace {
constexpr const char* kEnterScreen = "\033[?1049h\033[?25l\033[?7l\033[2J";
constexpr const char* kLeaveScreen = "\033[0m\033[?7h\033[?25h\033[?1049l";


volatile sig_atomic_t g_quit_requested = 0;
volatile sig_atomic_t g_resize_pending = 0;


void handle_quit_signal(int) {
    g_quit_requested = 1;
}


void handle_resize_signal(int) {
    g_resize_pending = 1;
}


void install_handler(int signal_number, void (*handler)(int)) {
    struct sigaction action;
    std::memset(&action, 0, sizeof(action));
    action.sa_handler = handler;
    sigaction(signal_number, &action, nullptr);
}


void write_all(const std::string& data) {
    size_t written = 0;

    while (written < data.size()) {
        ssize_t result = write(STDOUT_FILENO, data.data() + written, data.size() - written);

        if (result <= 0) {
            return;
        }

        written += static_cast<size_t>(result);
    }
}
}


TerminalSession::TerminalSession(): original_attributes_{}, active_(false) {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || tcgetattr(STDIN_FILENO, &original_attributes_) != 0) {
        return;
    }

    install_handler(SIGINT, handle_quit_signal);
    install_handler(SIGTERM, handle_quit_signal);
    install_handler(SIGHUP, handle_quit_signal);
    install_handler(SIGQUIT, handle_quit_signal);
    install_handler(SIGWINCH, handle_resize_signal);

    struct termios raw_attributes = original_attributes_;
    raw_attributes.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO | IEXTEN);
    raw_attributes.c_iflag &= ~static_cast<tcflag_t>(IXON);
    // Suspending with Ctrl+Z would leave the shell on a raw alternate screen
    raw_attributes.c_cc[VSUSP] = _POSIX_VDISABLE;
    raw_attributes.c_cc[VMIN] = 1;
    raw_attributes.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_attributes) != 0) {
        return;
    }

    active_ = true;
    write_all(kEnterScreen);
}


TerminalSession::~TerminalSession() {
    if (!active_) {
        return;
    }

    write_all(kLeaveScreen);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &original_attributes_);
}





bool TerminalSession::is_active() const {
    return active_;
}


bool TerminalSession::quit_requested() const {
    return g_quit_requested != 0;
}


TerminalSize TerminalSession::size() const {
    struct winsize window{};

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) != 0 || window.ws_row == 0 || window.ws_col == 0) {
        return TerminalSize{24, 80};
    }


    return TerminalSize{window.ws_row, window.ws_col};
}





// Only the rows that changed are rewritten, in a single write, which avoids flicker and keeps remote sessions light
void TerminalSession::draw(const std::vector<std::string>& lines) {
    std::string output;

    if (g_resize_pending != 0) {
        g_resize_pending = 0;
        previous_lines_.clear();
        output += "\033[2J";
    }

    for (size_t index = 0; index < lines.size(); index++) {
        if (index < previous_lines_.size() && previous_lines_[index] == lines[index]) {
            continue;
        }

        output += "\033[" + std::to_string(index + 1) + ";1H\033[2K" + lines[index];
    }

    if (lines.size() < previous_lines_.size()) {
        output += "\033[" + std::to_string(lines.size() + 1) + ";1H\033[J";
    }

    previous_lines_ = lines;
    write_all(output);
}
}