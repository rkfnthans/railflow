#include <charconv>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include "ConsoleSupport.hpp"
#include "NativeSerialLineTransport.hpp"
#include "SerialMonitor.hpp"

namespace
{
    template<typename T> T number(std::string_view value)
    {
        T parsed{};
        const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
            throw std::invalid_argument("Invalid numeric option");
        return parsed;
    }

    void usage()
    {
        std::cout << "Usage: railflow_serial_monitor <device> [--baud 115200] [--record path]\n"
                     "       [--timeout-ms 100] [--frames N] [--raw-rf1] (0 frames = continuous)\n"
                     "       [--led-control] read one host LED reply per --raw-rf1 frame\n";
    }

    bool forwardLedCommand(NativeSerialLineTransport& transport)
    {
        std::string command;
        if (!std::getline(std::cin, command)) return false;
        if (!command.empty() && command.back() == '\r') command.pop_back();
        if (command.size() != 8 || !command.starts_with("RFL1,") ||
            command.find_first_not_of("0GAR", 5) != std::string::npos)
            throw std::invalid_argument("Expected RFL1 followed by three LED colors (0, G, A, R)");
        command += '\n';
        transport.writeBytes(command);
        return true;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--help") { usage(); return 0; }
        if (argc < 2) { usage(); return 1; }
        SerialConfig config;
        config.stopRequested = consoleStopRequested;
        std::string recordPath;
        std::size_t maxFrames{};
        bool ledControl = false;
        auto format = SerialMonitorFormat::ByCar;
        for (int i = 2; i < argc; ++i)
        {
            const std::string_view option = argv[i];
            if (option == "--raw-rf1")
            {
                format = SerialMonitorFormat::RawRf1;
                continue;
            }
            if (option == "--led-control")
            {
                ledControl = true;
                continue;
            }
            if (++i == argc) throw std::invalid_argument("Missing option value");
            const std::string_view value = argv[i];
            if (option == "--baud") config.baudRate = number<unsigned int>(value);
            else if (option == "--record") recordPath = value;
            else if (option == "--frames") maxFrames = number<std::size_t>(value);
            else if (option == "--timeout-ms")
            {
                const auto timeout = number<unsigned int>(value);
                if (timeout == 0 || timeout > 60000) throw std::invalid_argument("Timeout must be 1..60000 ms");
                config.readTimeout = std::chrono::milliseconds{timeout};
            }
            else throw std::invalid_argument("Unknown option: " + std::string(option));
        }
        if (ledControl && format != SerialMonitorFormat::RawRf1)
            throw std::invalid_argument("--led-control requires --raw-rf1");
        installConsoleStopHandler();
        NativeSerialLineTransport transport(argv[1], config);
        std::unique_ptr<RawAdcCsvRecorder> recorder;
        if (!recordPath.empty()) recorder = std::make_unique<RawAdcCsvRecorder>(recordPath);
        auto& diagnostics = format == SerialMonitorFormat::RawRf1 ? std::cerr : std::cout;
        diagnostics << "Serial opened: " << argv[1] << " baud=" << config.baudRate << '\n' << std::flush;
        std::function<bool()> afterFrame;
        if (ledControl) afterFrame = [&] { return forwardLedCommand(transport); };
        const auto stats = runSerialMonitor(transport, std::cout, std::cerr, recorder.get(),
            consoleStopRequested, maxFrames, format, afterFrame);
        diagnostics << "valid_frames=" << stats.validFrames << " invalid_lines=" << stats.invalidLines
                  << " overlong_lines=" << transport.discardedOverlongLines() << '\n';
        // RAII also closes both resources on all exception paths.
        transport.close();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Serial monitor: " << error.what() << '\n';
        printCommandLineDiagnostics(argc, argv);
        return 1;
    }
}
