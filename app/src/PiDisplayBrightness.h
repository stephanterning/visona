#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace visona
{

/** DDC/CI luminance for one connected HDMI display on a Raspberry Pi. Call off the UI thread. */
struct PiDisplayBrightness
{
    [[nodiscard]] static std::optional<PiDisplayBrightness> read();
    [[nodiscard]] std::optional<PiDisplayBrightness> setPercent(int percent) const;
    [[nodiscard]] int percent() const;

private:
    struct Display
    {
        std::filesystem::path connector;
        std::filesystem::path bus;
        std::string edid;
        bool operator==(const Display&) const = default;
    };

    PiDisplayBrightness(Display display, int current, int maximum);

    [[nodiscard]] static std::optional<Display> connectedDisplay();
    [[nodiscard]] static std::optional<PiDisplayBrightness> read(const Display& display, int fd);

    Display display_;
    int current_;
    int maximum_;
};

} // namespace visona
