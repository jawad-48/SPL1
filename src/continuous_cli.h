#pragma once
#include "application_session.h"
#include <iosfwd>

namespace baseline {

struct ContinuousCliOptions {
    ApplicationConfig application;
    std::optional<size_t> frameLimit;
    bool noninteractive = false;
};

ContinuousCliOptions parseContinuousOptions(const std::vector<std::string>& args);
void renderApplicationSnapshot(const ApplicationSnapshot& snapshot, std::ostream& out);
void printContinuousHelp(std::ostream& out);

// Stream-based controller; caller owns prepared application resources.
int runContinuousSession(ApplicationSession& app, const ContinuousCliOptions& options,
                         std::istream& in, std::ostream& out, std::ostream& err);
// Production entry point: selection before full-data/model setup, no fallback.
int runContinuousCli(const std::vector<std::string>& args,
                     std::istream& in, std::ostream& out, std::ostream& err);

} // namespace baseline
