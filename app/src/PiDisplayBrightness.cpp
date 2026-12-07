#include "PiDisplayBrightness.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <linux/i2c-dev.h>
#include <numeric>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace visona
{

namespace
{

using namespace std::chrono_literals;
namespace fs = std::filesystem;

constexpr auto luminance = std::uint8_t{0x10};
constexpr auto displayAddress = 0x37;
constexpr auto hostAddress = std::uint8_t{0x51};
constexpr auto virtualHostAddress = std::uint8_t{0x50};

std::string readFile(const fs::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}

class DdcBus
{
public:
    explicit DdcBus(const fs::path& path)
        : fd_(::open(path.c_str(), O_RDWR | O_CLOEXEC))
    {
        if (fd_ >= 0 && ::ioctl(fd_, I2C_SLAVE, displayAddress) < 0)
        {
            ::close(fd_);
            fd_ = -1;
        }
    }

    ~DdcBus()
    {
        if (fd_ >= 0)
            ::close(fd_);
    }

    DdcBus(const DdcBus&) = delete;
    DdcBus& operator=(const DdcBus&) = delete;

    int fd() const
    {
        return fd_;
    }

private:
    int fd_;
};

template <std::size_t size>
std::uint8_t checksum(const std::array<std::uint8_t, size>& bytes, std::uint8_t address)
{
    return std::accumulate(bytes.begin(), bytes.end(), address,
                           [](std::uint8_t sum, std::uint8_t byte)
                           { return static_cast<std::uint8_t>(sum ^ byte); });
}

template <std::size_t size>
bool sendCommand(int fd, std::array<std::uint8_t, size> bytes)
{
    bytes.back() = checksum(bytes, displayAddress << 1);
    return ::write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size());
}

} // namespace

PiDisplayBrightness::PiDisplayBrightness(Display display, int current, int maximum)
    : display_(std::move(display))
    , current_(current)
    , maximum_(maximum)
{
}

std::optional<PiDisplayBrightness::Display> PiDisplayBrightness::connectedDisplay()
{
    std::error_code error;
    std::optional<fs::path> hdmi;
    for (fs::directory_iterator it("/sys/class/drm", error), end; !error && it != end;
         it.increment(error))
    {
        const auto& path = it->path();
        if (path.filename().string().find("-HDMI-A-") == std::string::npos ||
            readFile(path / "status") != "connected\n")
            continue;

        // With two connected HDMI displays, the slider would have an ambiguous target.
        if (hdmi)
            return std::nullopt;
        hdmi = path;
    }

    if (error || !hdmi)
        return std::nullopt;
    const auto adapter = fs::read_symlink(*hdmi / "ddc", error).filename();
    auto edid = readFile(*hdmi / "edid");
    if (error || !adapter.string().starts_with("i2c-") || edid.empty())
        return std::nullopt;
    return Display{*hdmi, fs::path("/dev") / adapter, std::move(edid)};
}

std::optional<PiDisplayBrightness> PiDisplayBrightness::read()
{
    if (!readFile("/proc/device-tree/model").starts_with("Raspberry Pi "))
        return std::nullopt;

    const auto display = connectedDisplay();
    if (!display)
        return std::nullopt;
    const DdcBus bus(display->bus);
    return read(*display, bus.fd());
}

std::optional<PiDisplayBrightness> PiDisplayBrightness::read(const Display& display, int fd)
{
    if (fd < 0)
        return std::nullopt;

    // VESA DDC/CI Get VCP Feature. Allow the monitor time to prepare a reply.
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        const auto sent =
            sendCommand(fd, std::array<std::uint8_t, 5>{hostAddress, 0x82, 0x01, luminance, 0});
        std::this_thread::sleep_for(100ms);
        std::array<std::uint8_t, 11> reply{};
        if (!sent || ::read(fd, reply.data(), reply.size()) != static_cast<ssize_t>(reply.size()) ||
            reply[0] != (displayAddress << 1) || reply[1] != 0x88 || reply[2] != 0x02 ||
            reply[4] != luminance || checksum(reply, virtualHostAddress) != 0)
            continue;

        const auto maximum = (reply[6] << 8) | reply[7];
        const auto current = (reply[8] << 8) | reply[9];
        if (reply[3] != 0 || maximum <= 0 || current > maximum)
            return std::nullopt;

        return PiDisplayBrightness(display, current, maximum);
    }
    return std::nullopt;
}

std::optional<PiDisplayBrightness> PiDisplayBrightness::setPercent(int percent) const
{
    if (connectedDisplay() != display_)
        return std::nullopt;
    const DdcBus bus(display_.bus);
    if (bus.fd() < 0)
        return std::nullopt;

    const auto value = std::max(1, (std::clamp(percent, 1, 100) * maximum_ + 50) / 100);
    const auto sent =
        sendCommand(bus.fd(), std::array<std::uint8_t, 7>{hostAddress, 0x84, 0x03, luminance,
                                                          static_cast<std::uint8_t>(value >> 8),
                                                          static_cast<std::uint8_t>(value), 0});
    if (!sent)
        return std::nullopt;
    // DDC/CI requires at least 50 ms before the next command after Set VCP.
    std::this_thread::sleep_for(55ms);
    return read(display_, bus.fd());
}

int PiDisplayBrightness::percent() const
{
    return (current_ * 100 + maximum_ / 2) / maximum_;
}

} // namespace visona
