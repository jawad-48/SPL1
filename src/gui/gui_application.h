#pragma once
#include "../application_session.h"

namespace baseline {

// Framework-independent owner for the eventual desktop application.
// Run setup_full_data before construction. No fixture fallback.
class GuiApplication {
public:
    explicit GuiApplication(ApplicationConfig config);
    GuiApplication(const GuiApplication&) = delete;
    GuiApplication& operator=(const GuiApplication&) = delete;
    GuiApplication(GuiApplication&&) = delete;
    GuiApplication& operator=(GuiApplication&&) = delete;

    size_t rows() const { return series_.rows(); }
    ApplicationSession& session() & { return session_; }
    const ApplicationSession& session() const & { return session_; }
    ApplicationSession& session() && = delete;
    const ApplicationSession& session() const && = delete;

private:
    // Destruction runs in reverse order: the borrowing session dies first.
    const TrafficSeries series_;
    const SessionModels models_;
    const std::vector<routing::DistanceRecord> distances_;
    ApplicationSession session_;
};

} // namespace baseline
