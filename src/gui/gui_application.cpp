#include "gui_application.h"

namespace baseline {

GuiApplication::GuiApplication(ApplicationConfig config)
    : series_(loadTrafficSeries(BaselineConfig().dataPath)),
      models_(series_),
      distances_(routing::loadSensorDistances("data/sensor_distances.csv")),
      session_(models_.forecaster(),series_,distances_,std::move(config)) {}

} // namespace baseline
