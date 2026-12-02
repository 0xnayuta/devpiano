#pragma once

#include <juce_core/juce_core.h>
#include <optional>

namespace devpiano::test {

struct CommandLineOptions {
    bool verbose = false;
    bool includeFiles = false;
    bool includeJuce = false;
    bool showHelp = false;
    juce::String categoryFilter;
    juce::String nameFilter;
    juce::Array<juce::String> skipCategories = { "Files" };

    static std::optional<CommandLineOptions> parse(int argc, char** argv, juce::String& errorMessage) {
        CommandLineOptions options;

        for (int i = 1; i < argc; ++i) {
            const juce::String arg(argv[i]);
            if (arg == "--verbose" || arg == "-v") {
                options.verbose = true;
            } else if (arg == "--include-files") {
                options.includeFiles = true;
            } else if (arg == "--include-juce") {
                options.includeJuce = true;
            } else if (arg == "--skip-category" || arg == "--category" || arg == "--name") {
                if (i + 1 >= argc) {
                    errorMessage = "Error: " + arg + " requires a value.";
                    return std::nullopt;
                }
                const juce::String value(argv[++i]);
                if (value.isEmpty()) {
                    errorMessage = "Error: " + arg + " requires a non-empty value.";
                    return std::nullopt;
                }
                if (arg == "--skip-category") {
                    options.skipCategories.add(value);
                } else if (arg == "--category") {
                    options.categoryFilter = value;
                } else {
                    options.nameFilter = value;
                }
            } else if (arg == "--help" || arg == "-h") {
                options.showHelp = true;
                return options;
            } else {
                errorMessage = "Error: unknown argument '" + arg + "'.";
                return std::nullopt;
            }
        }

        // TEST-020: Mutually exclusive filter flags must report error explicitly.
        if (options.categoryFilter.isNotEmpty() && options.nameFilter.isNotEmpty()) {
            errorMessage = "Error: --category and --name are mutually exclusive; pass only one.";
            return std::nullopt;
        }

        if (options.includeFiles) {
            options.skipCategories.removeAllInstancesOf("Files");
        }

        return options;
    }
};

} // namespace devpiano::test
