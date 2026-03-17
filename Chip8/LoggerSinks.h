#pragma once

#include <Logger.h>
#include <vector>

#define CreateLoggerSinks(variableName, fileName) \
    std::vector<std::shared_ptr<LoggerSinkInterface>> variableName{ \
    std::make_shared<ConsoleLoggerSink>(), \
    std::make_shared<FileLoggerSink>(std::string("logs/") + fileName + ".log") \
};
/// end