#pragma once

#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdlib>
#include "database.h"

namespace test
{
    class CaptureOutput
    {
        std::ostringstream messages;
        std::ostream &stream;
        std::streambuf *previous;
    public:
        explicit CaptureOutput(std::ostream &stream)
            : stream(stream), previous(stream.rdbuf(messages.rdbuf())) {}
        ~CaptureOutput() { stream.rdbuf(previous); }
        std::string str() const { return messages.str(); }
    };

    class TempDirectory
    {
        std::filesystem::path path;
    public:
        TempDirectory()
        {
            auto pattern = (std::filesystem::temp_directory_path() / "spinodb-XXXXXX").string();
            if (!mkdtemp(pattern.data()))
                throw std::runtime_error("Cannot create temporary test directory");
            path = pattern;
        }

        ~TempDirectory() { std::filesystem::remove_all(path); }
        std::string file(const std::string &name) const { return (path / name).string(); }
    };

    inline std::string contents(const std::string &path)
    {
        std::ifstream input(path, std::ios::binary);
        assert(input);
        std::ostringstream out;
        out << input.rdbuf();
        return out.str();
    }

    template<class Exception, class Function>
    void expect_error(Function call)
    {
        try {
            call();
        } catch (const Exception &e) {
            assert(e.what() && *e.what());
            return;
        }
        assert(false && "Expected an exception");
    }
}
