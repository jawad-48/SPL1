# GUI foundation — Task 30 preparation (approval pending)

## Status
Starting main: 1ca2a07ac3816404c871a36fff05608af95cda79.
Task 29 regression (47520245644) and full METR-LA (47520245655) passed.
No supervisor-approved GUI framework is recorded. This branch contains
framework-independent preparation only. No GUI toolkit has been linked,
no main window has been created, and no graphical execution is claimed.
Do not merge or mark Task 30 complete before approval and verified window
implementation. Task 31 remains blocked by this gate.

## Framework evaluation
All three candidates can be used with C++17 on Windows and Linux, subject
to compiler and version compatibility. Installation and suitability ratings
are engineering judgments, not measured benchmarks.

| Criterion | Qt 6 Widgets | FLTK 1.4 | SFML 3 |
|---|---|---|---|
| Dependency/install burden | Moderate; Qt SDK or distro dev package | Low; smaller toolkit | Low/moderate; graphics deps |
| Forms and data tables | Extensive built-in widgets and layout managers | Basic widgets; custom table/drawing work | Custom forms/widgets needed |
| Sensor visualization | QGraphicsScene/QGraphicsView or QWidget painting | Custom drawing | Hardware-accelerated 2D |
| Timer | QTimer | Timeout callbacks | Clock and event loop |
| Resizing | Layout managers | Resizable widgets/groups | Mostly manual |
| Readability | Standard widget/layout code; simple signal connections | Simple callbacks; more custom drawing | More handwritten form logic |
| CI strategy | Qt offscreen platform; virtual display for screenshot checks | Virtual display | Virtual display |
| License | Qt Widgets LGPL/GPL or commercial; comply with chosen terms | LGPL v2 with exceptions | zlib/png |

Recommended, not approved: Qt 6 Widgets, C++ only, no QML/JS/HTML.
It reduces custom form/table code; QGraphicsView supports later waypoint
visualization. FLTK is the lightweight fallback if dependency constraints
dominate. SFML is better for custom 2D rendering than form-driven dashboards.
Use a supported Qt release compatible with the existing C++17 and build
environment; pin and verify the version after approval.
Official references:
- https://doc.qt.io/qt-6/qtwidgets-index.html
- https://doc.qt.io/qt-6/supported-platforms.html
- https://doc.qt.io/qt-6/licensing.html
- https://doc.qt.io/qt-6/qtimer.html
- https://www.fltk.org/
- https://www.fltk.org/doc-1.4/classFl.html
- https://www.sfml-dev.org/faq/build-use/
- https://www.sfml-dev.org/faq/general/
- https://www.sfml-dev.org/license/

## Framework-independent ownership
src/gui/gui_application.h/.cpp define GuiApplication. Its members are
declared in dependency order: const TrafficSeries, const SessionModels,
const distance records, then ApplicationSession. Reverse destruction order
destroys the borrowing session first. Copy/move construction and assignment
are deleted to prevent moving referenced resources. The application owns
the dataset/model lifetime; the future main window must not outlive it.
The session() accessor is lvalue-only and delegates all work to the existing
ApplicationSession. No duplicate forecast, classification or graph logic.
Initial configuration uses the existing validation and default values.
Constructor exceptions are setup failures; the future GUI should display
them and disable processing rather than substitute a fixture.
The owner is not yet connected to graphical widgets.

Full data setup is a prerequisite: setup_full_data verifies the raw dataset
checksum and produces validated processed data. The owner uses only
BaselineConfig().dataPath and SessionModels' full-series/checkpoint checks;
it does not independently rehash the raw archive at runtime. Do not present
dimension checks as an independent checksum verification.

## Proposed window layout (not a screenshot)
Resizable dashboard, conventional widget layouts, minimum usable size.
Header: title, session status, observation and forecast timestamps.
Left controls: input source, model, horizon, R1-R6 endpoints, historical
start row/time and playback interval, step/play/pause/reset, manual timestamp
and six speed fields. Central panel: schematic six-sensor network (Task 31)
with clear legend and no invented geographic road geometry. Right/bottom:
six-sensor observation/forecast table, best and alternative route/ETA,
leg detail, and error or unavailable-state messages. Initial foundation
must show no forecast or route, not zero speeds or fake ETA. Controls for
Tasks 31-33 must be disabled or clearly identified as placeholders.
Proposed accessible palette: heavy #B42318, moderate #946200, free-flow
#13795B, unavailable #667085; always accompany color with text labels.

## Build and verification
From repository root:
    cmake -S . -B build -DSPL1_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    ctest --test-dir build --output-on-failure
    cmake --build build --target setup_full_data
    ./build/test_gui_application --full

The default headless build links no graphical toolkit. SPL1_BUILD_GUI=ON
currently fails explicitly with an approval/implementation pending message;
this is an intentional temporary gate, not a completed GUI build or
missing-dependency test. Once approved, replace it with the approved toolkit's
required package lookup and optional graphical executable target. Proposed
Qt approach: find_package(Qt6 REQUIRED COMPONENTS Widgets), link Qt6::Widgets
to the GUI executable only. On Linux use a compatible distribution Qt 6
development package or Qt SDK; on Windows use compatible Qt SDK/compiler
kits and set CMAKE_PREFIX_PATH as needed. Exact tested platform/version,
installation instructions and executable location remain pending.

test_gui_application verifies noncopyable/nonmovable ownership at compile
time and existing configuration validation. Its full invocation constructs
the owner from the verified full dataset, checks initial empty state,
eight final historical NN frames, end/reset, explicit manual LR 30-minute
reconfiguration and atomic rejection. Full-only test skips if full data is
absent; full CI explicitly executes it after checksum-verified setup.
CI also checks explicit rejection of SPL1_BUILD_GUI=ON while approval is
pending. Actual Task 30 preparation CI results are not yet recorded here.

## Future integration
Task 31: use canonical sensor IDs and validated endpoint selection; keep
network schematic distinct from a physical road map.
Task 32: render ApplicationSnapshot values, never recalculate route costs
or interpret missing results as zero. Display observation provenance, target
timestamp, raw available speeds, labels, best/alternate paths and leg costs.
Task 33: connect controls to configure, advance, advanceElapsed, pause,
resume, reset and submitText. Use one GUI thread, short timer increments,
publish every returned snapshot, stop at exhaustion and clear results on
successful reset/reconfigure. Do not retain references to session.latest()
across mutation. Rejected manual input publishes no new result. A valid
unavailable result replaces earlier route/ETA.
No actual GUI execution, screenshot, GUI performance result or framework
approval is claimed. Existing waypoint, speed-band and snapshot ETA
limitations remain. Preserve headless builds and all 43 existing tests.
