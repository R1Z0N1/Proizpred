#pragma once

#include "core/Types.h"
#include <iosfwd>
#include <string>

namespace pe
{
    class Enterprise;

    class ConsoleUi
    {
    public:
        // Предприятие и оба потока принадлежат вызывающему коду.
        ConsoleUi(Enterprise& enterprise, std::istream& input, std::ostream& output);

        // Открыть начальный JSON, если задан, и обрабатывать команды до выхода или EOF.
        void run(const std::string& initialFile = {}, const std::string& exampleFile = {});

    private:
        std::string line(const char* prompt);
        Priority priority();
        void execute(int command);
        void journal(bool filtered);
        bool startSession();
        std::string chooseFile();
        void load(const std::string& file);
        void save();
        void editCatalog(int command);
        void protectChanges();
        bool confirm(const char* prompt);

        Enterprise& enterprise_;
        std::istream& in_;
        std::ostream& out_;
        std::string exampleFile_;
        bool dirty_ = false;
    };
}
