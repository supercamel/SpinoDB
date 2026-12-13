#ifndef SPINO_JOURNAL_H
#define SPINO_JOURNAL_H

#include <string>
#include <iostream>
#include <fstream>

namespace Spino
{
    class JournalWriter
    {
    public:
        JournalWriter()
        {
            path = "";
            enabled = false;
        }

        void append(const std::string &cmd)
        {
            append(cmd.data(), cmd.size());
        }

        void append(const char *cmd, size_t length)
        {
            if (!enabled)
                return;
            if (!output.is_open())
                output.open(path, std::ios::out | std::ios::app);
            // Keep each record visible immediately, including to other readers.
            output.write(cmd, length).put('\n').flush();
            if (!output)
            {
                output.close();
                std::cout << "SpinoDB:: Error writing to journal" << std::endl;
            }
        }

        void set_enabled(bool e)
        {
            if (!e && output.is_open())
                output.close();
            enabled = e;
        }

        bool get_enabled() const
        {
            return enabled; 
        }

        void set_path(const std::string &_path)
        {
            if (output.is_open() && path != _path)
                output.close();
            path = _path;
        }

        const char *get_path() const
        {
            return path.c_str();
        }

    private:
        std::ofstream output;
        std::string path;
        bool enabled;
    };
};

#endif
