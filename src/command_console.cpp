#include "command_console.hpp"

#include <algorithm>
#include <cctype>

namespace eager {
namespace {

std::string_view trim(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
    return text;
}

bool equalsIgnoreCase(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (std::tolower(static_cast<unsigned char>(left[index])) !=
            std::tolower(static_cast<unsigned char>(right[index]))) {
            return false;
        }
    }
    return true;
}

} // namespace

ParsedCommand parseCommand(std::string_view text) {
    text = trim(text);
    if (equalsIgnoreCase(text, "/help")) {
        return {.kind = CommandKind::help, .error = {}};
    }
    constexpr std::string_view weatherPrefix = "/weather";
    if (text.size() < weatherPrefix.size() || !equalsIgnoreCase(text.substr(0, weatherPrefix.size()), weatherPrefix)) {
        return {};
    }
    text.remove_prefix(weatherPrefix.size());
    text = trim(text);
    if (text.empty()) {
        return {.kind = CommandKind::weather, .weather = WeatherCommand::query, .error = {}};
    }
    struct Choice {
        std::string_view name;
        WeatherCommand command;
    };
    constexpr Choice choices[]{
        {"clear", WeatherCommand::clear}, {"rain", WeatherCommand::rain},
        {"snow", WeatherCommand::snow}, {"storm", WeatherCommand::storm},
        {"fog", WeatherCommand::fog}, {"auto", WeatherCommand::automatic},
    };
    for (const Choice choice : choices) {
        if (equalsIgnoreCase(text, choice.name)) {
            return {.kind = CommandKind::weather, .weather = choice.command, .error = {}};
        }
    }
    return {.error = "Usage: /weather <clear|rain|snow|storm|fog|auto>"};
}

void CommandConsole::open() {
    active_ = true;
    buffer_.fill(0);
    buffer_[0] = '/';
    length_ = 1;
    historyCursor_ = historyCount_;
}

void CommandConsole::cancel() {
    active_ = false;
    length_ = 0;
    buffer_[0] = 0;
    historyCursor_ = historyCount_;
}

void CommandConsole::insert(char character) {
    if (!active_ || length_ >= maximumCommandLength || character < 32 || character > 126) {
        return;
    }
    buffer_[length_++] = character;
    buffer_[length_] = 0;
}

void CommandConsole::backspace() {
    if (!active_ || length_ <= 1) {
        return;
    }
    buffer_[--length_] = 0;
}

void CommandConsole::loadHistory(std::size_t index) {
    if (index >= historyCount_) {
        buffer_.fill(0);
        buffer_[0] = '/';
        length_ = 1;
        return;
    }
    buffer_ = history_[index];
    length_ = historyLengths_[index];
}

void CommandConsole::historyPrevious() {
    if (!active_ || historyCount_ == 0) {
        return;
    }
    if (historyCursor_ > 0) {
        --historyCursor_;
    }
    loadHistory(historyCursor_);
}

void CommandConsole::historyNext() {
    if (!active_ || historyCursor_ >= historyCount_) {
        return;
    }
    ++historyCursor_;
    loadHistory(historyCursor_);
}

void CommandConsole::submit() {
    if (!active_) {
        return;
    }
    submission_ = buffer_;
    submissionLength_ = length_;
    hasSubmission_ = true;
    if (length_ > 1) {
        if (historyCount_ == historyCapacity) {
            for (std::size_t index = 1; index < historyCapacity; ++index) {
                history_[index - 1] = history_[index];
                historyLengths_[index - 1] = historyLengths_[index];
            }
            --historyCount_;
        }
        history_[historyCount_] = buffer_;
        historyLengths_[historyCount_] = length_;
        ++historyCount_;
    }
    active_ = false;
    historyCursor_ = historyCount_;
}

void CommandConsole::setFeedback(std::string_view message, double expiresAt) {
    feedbackLength_ = std::min(message.size(), maximumFeedbackLength);
    std::copy_n(message.begin(), feedbackLength_, feedback_.begin());
    feedback_[feedbackLength_] = 0;
    feedbackExpiresAt_ = expiresAt;
}

std::string_view CommandConsole::feedback(double currentTime) const {
    return currentTime <= feedbackExpiresAt_ ? std::string_view(feedback_.data(), feedbackLength_)
                                             : std::string_view{};
}

} // namespace eager
