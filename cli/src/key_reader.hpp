// cli/src/key_reader.hpp
#pragma once

#include <string>
#include <vector>





namespace bettercpu::cli {
enum class KeyType {
    None,
    Up,
    Down,
    Left,
    Right,
    Enter,
    Tab,
    PageUp,
    PageDown,
    Home,
    End,
    Escape,
    Backspace,
    Character,
};


struct KeyPress {
    KeyType type;
    char character;
};


class KeyReader {
public:
    std::vector<KeyPress> read_keys(int timeout_ms);
    bool input_closed() const;

private:
    bool fill_buffer(int timeout_ms);
    KeyPress take_key();
    KeyPress take_escape_key();
    std::string buffer_;
    bool input_closed_ = false;
};
}