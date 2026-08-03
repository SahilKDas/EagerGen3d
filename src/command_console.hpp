#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace eager {

enum class CommandKind {
    invalid,
    help,
    weather,
};

enum class WeatherCommand {
    query,
    clear,
    rain,
    snow,
    storm,
    fog,
    automatic,
};

struct ParsedCommand {
    CommandKind kind{CommandKind::invalid};
    WeatherCommand weather{WeatherCommand::query};
    std::string_view error{"Unknown command. Type /help."};

    [[nodiscard]] bool valid() const { return kind != CommandKind::invalid; }
};

[[nodiscard]] ParsedCommand parseCommand(std::string_view text);

class CommandConsole {
public:
    static constexpr std::size_t maximumCommandLength = 128;
    static constexpr std::size_t historyCapacity = 16;
    static constexpr std::size_t maximumFeedbackLength = 192;

    void open();
    void cancel();
    void insert(char character);
    void backspace();
    void historyPrevious();
    void historyNext();
    void submit();

    [[nodiscard]] bool active() const { return active_; }
    [[nodiscard]] std::string_view text() const { return {buffer_.data(), length_}; }
    [[nodiscard]] bool hasSubmission() const { return hasSubmission_; }
    [[nodiscard]] std::string_view submission() const { return {submission_.data(), submissionLength_}; }
    void clearSubmission() { hasSubmission_ = false; }

    void setFeedback(std::string_view message, double expiresAt);
    [[nodiscard]] std::string_view feedback(double currentTime) const;

private:
    using TextBuffer = std::array<char, maximumCommandLength + 1>;

    void loadHistory(std::size_t index);

    TextBuffer buffer_{};
    TextBuffer submission_{};
    std::array<TextBuffer, historyCapacity> history_{};
    std::array<std::size_t, historyCapacity> historyLengths_{};
    std::array<char, maximumFeedbackLength + 1> feedback_{};
    std::size_t length_{};
    std::size_t submissionLength_{};
    std::size_t historyCount_{};
    std::size_t historyCursor_{};
    std::size_t feedbackLength_{};
    double feedbackExpiresAt_{};
    bool active_{};
    bool hasSubmission_{};
};

} // namespace eager
