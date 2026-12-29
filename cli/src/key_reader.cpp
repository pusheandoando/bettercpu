// cli/src/key_reader.cpp
#include "key_reader.hpp"

#include <poll.h>
#include <unistd.h>





namespace bettercpu::cli {
namespace {
// A lone Escape and the start of an arrow key sequence share the first byte, only the delay tells them apart
constexpr int kEscapeSequenceTimeoutMs = 30;

KeyType decode_tilde_sequence(const std::string& parameters) {
    if (parameters == "1" || parameters == "7") {
        return KeyType::Home;
    }

    if (parameters == "4" || parameters == "8") {
        return KeyType::End;
    }

    if (parameters == "5") {
        return KeyType::PageUp;
    }

    if (parameters == "6") {
        return KeyType::PageDown;
    }


    return KeyType::None;
}


KeyType decode_sequence(char final_byte, const std::string& parameters) {
    switch (final_byte) {
        case 'A':
            return KeyType::Up;
        case 'B':
            return KeyType::Down;
        case 'C':
            return KeyType::Right;
        case 'D':
            return KeyType::Left;
        case 'H':
            return KeyType::Home;
        case 'F':
            return KeyType::End;
        case '~':
            return decode_tilde_sequence(parameters);
        default:
            return KeyType::None;
    }
}
}


std::vector<KeyPress> KeyReader::read_keys(int timeout_ms) {
    std::vector<KeyPress> keys;
    fill_buffer(timeout_ms);

    while (!buffer_.empty()) {
        KeyPress key = take_key();

        if (key.type != KeyType::None) {
            keys.push_back(key);
        }
    }


    return keys;
}


bool KeyReader::input_closed() const {
    return input_closed_;
}





bool KeyReader::fill_buffer(int timeout_ms) {
    struct pollfd descriptor{};
    descriptor.fd = STDIN_FILENO;
    descriptor.events = POLLIN;

    if (poll(&descriptor, 1, timeout_ms) <= 0) {
        return false;
    }

    char chunk[64];
    ssize_t bytes_read = read(STDIN_FILENO, chunk, sizeof(chunk));

    if (bytes_read <= 0) {
        input_closed_ = true;

        return false;
    }

    buffer_.append(chunk, static_cast<size_t>(bytes_read));


    return true;
}


KeyPress KeyReader::take_key() {
    char character = buffer_.front();

    if (character == '\033') {
        return take_escape_key();
    }

    buffer_.erase(0, 1);

    if (character == '\r' || character == '\n') {
        return KeyPress{KeyType::Enter, 0};
    }

    if (character == '\t') {
        return KeyPress{KeyType::Tab, 0};
    }

    if (character == 127 || character == '\b') {
        return KeyPress{KeyType::Backspace, 0};
    }

    if (character >= 32 && character < 127) {
        return KeyPress{KeyType::Character, character};
    }


    return KeyPress{KeyType::None, 0};
}


KeyPress KeyReader::take_escape_key() {
    if (buffer_.size() == 1) {
        fill_buffer(kEscapeSequenceTimeoutMs);
    }

    if (buffer_.size() == 1 || (buffer_[1] != '[' && buffer_[1] != 'O')) {
        buffer_.erase(0, 1);

        return KeyPress{KeyType::Escape, 0};
    }

    size_t final_position = 2;

    while (final_position < buffer_.size() && (buffer_[final_position] < '@' || buffer_[final_position] > '~')) {
        final_position++;
    }

    if (final_position >= buffer_.size()) {
        buffer_.clear();

        return KeyPress{KeyType::None, 0};
    }

    char final_byte = buffer_[final_position];
    std::string parameters = buffer_.substr(2, final_position - 2);
    buffer_.erase(0, final_position + 1);
    KeyType key_type = decode_sequence(final_byte, parameters);


    return KeyPress{key_type, 0};
}
}