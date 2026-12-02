#include <JuceHeader.h>

#include "TestRunnerOptions.h"

#include <array>
#include <string>
#include <vector>

class TestRunnerOptionsTest final : public juce::UnitTest {
public:
    TestRunnerOptionsTest()
        : juce::UnitTest("TestRunner: command-line options", "DevPiano/TestRunner") {
    }

    void runTest() override {
        testCase("--include-files does not enable all JUCE tests", [&] {
            auto options = parse({ "devpiano_tests", "--include-files" });
            expect(options.has_value());
            if (!options.has_value()) {
                return;
            }
            expect(options->includeFiles);
            expect(!options->includeJuce, "include-files must not imply include-juce");
            expect(!options->skipCategories.contains("Files"));
        });

        testCase("--include-juce keeps the Files skip", [&] {
            auto options = parse({ "devpiano_tests", "--include-juce" });
            expect(options.has_value());
            if (options.has_value()) {
                expect(options->includeJuce);
                expect(!options->includeFiles);
                expect(options->skipCategories.contains("Files"));
            }
        });

        testCase("unknown arguments are rejected", [&] {
            auto options = parse({ "devpiano_tests", "--typo" });
            expect(!options.has_value());
            expect(lastError.contains("unknown argument"));
        });

        testCase("filter flags require values", [&] {
            auto options = parse({ "devpiano_tests", "--name" });
            expect(!options.has_value());
            expect(lastError.contains("requires a value"));

            options = parse({ "devpiano_tests", "--category", "" });
            expect(!options.has_value());
            expect(lastError.contains("non-empty"));
        });

        testCase("category and name remain mutually exclusive", [&] {
            auto options = parse({ "devpiano_tests", "--category", "DevPiano/UI", "--name", "ViewHost" });
            expect(!options.has_value());
            expect(lastError.contains("mutually exclusive"));
        });
    }

private:
    std::optional<devpiano::test::CommandLineOptions> parse(const std::vector<std::string>& args) {
        argvStorage.clear();
        argvStorage.reserve(args.size());
        for (const auto& arg : args) {
            argvStorage.push_back(arg);
        }
        std::vector<char*> argv;
        argv.reserve(argvStorage.size());
        for (auto& arg : argvStorage) {
            argv.push_back(arg.data());
        }
        lastError.clear();
        return devpiano::test::CommandLineOptions::parse(static_cast<int>(argv.size()), argv.data(), lastError);
    }

    std::vector<std::string> argvStorage;
    juce::String lastError;
};

static TestRunnerOptionsTest testRunnerOptionsTest;
