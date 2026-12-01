/**************************************************************************
 *   This file is part of PRAXIS.                                         *
 *                                                                        *
 *   Author: Ivo Filot <ivo@ivofilot.nl>                                  *
 *                                                                        *
 *   PRAXIS is free software:                                             *
 *   you can redistribute it and/or modify it under the terms of the      *
 *   GNU General Public License as published by the Free Software         *
 *   Foundation, either version 3 of the License, or (at your option)     *
 *   any later version.                                                   *
 *                                                                        *
 *   PRAXIS is distributed in the hope that it will be useful,            *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty          *
 *   of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.              *
 *   See the GNU General Public License for more details.                 *
 *                                                                        *
 *   You should have received a copy of the GNU General Public License    *
 *   along with this program.  If not, see http://www.gnu.org/licenses/.  *
 *                                                                        *
 **************************************************************************/

#include <QApplication>
#include <QCommandLineParser>
#include <QSurfaceFormat>
#include <QTimer>

#include "config.h"
#include "gui/main_window.h"
#include "util/message_log.h"

int main(int argc, char* argv[]) {
    // diagnostic messages go to Help -> Message log instead of the terminal
    MessageLog::install();

    QCoreApplication::setOrganizationName("IMC");
    QCoreApplication::setOrganizationDomain("tue.nl");
    QCoreApplication::setApplicationName(PROGRAM_NAME);
    QCoreApplication::setApplicationVersion(PROGRAM_VERSION);

    // OpenGL 3.3 core profile (required on macOS)
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(24);
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);

    QCommandLineParser parser;
    parser.setApplicationDescription("Graphical user interface for the PyQInt (Hartree-Fock) and PyDFT (DFT) programs");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("file", "Molecule (.xyz) or result (.json) to open");
    QCommandLineOption opt_screenshot("screenshot",
        "Render the main window to an image file and quit (used for documentation).", "image");
    parser.addOption(opt_screenshot);
    QCommandLineOption opt_tab("results-tab",
        "Tab of the results panel to show (summary, orbitals, diagram, charges, matrices, optimization, vibrations).", "tab");
    parser.addOption(opt_tab);
    QCommandLineOption opt_show("show",
        "Window to open: gallery (orbital gallery) or bonding (bonding analysis) of a result, or log (message log). "
        "With --screenshot, this window is captured instead of the main window.", "window");
    parser.addOption(opt_show);
    QCommandLineOption opt_verbose("verbose",
        "Also print debug messages to the terminal (they are always available via Help -> Message log).");
    parser.addOption(opt_verbose);
    parser.process(app);
    MessageLog::instance()->set_echo_all(parser.isSet(opt_verbose));

    MainWindow window;
    window.show();

    QWidget* captured = &window;
    const QStringList files = parser.positionalArguments();
    if(!files.isEmpty()) {
        const QString file = files.front();
        const QString tab = parser.value(opt_tab);
        const QString show = parser.value(opt_show);
        QTimer::singleShot(250, &window, [&window, &captured, file, tab, show]() {
            window.open_file(file);
            if(!tab.isEmpty()) {
                window.show_results_tab(tab);
            }
            if(!show.isEmpty()) {
                QWidget* w = window.show_tool_window(show);
                if(w != nullptr) {
                    captured = w;
                }
            }
        });
    }

    if(parser.isSet(opt_screenshot)) {
        const QString image = parser.value(opt_screenshot);
        const int delay = parser.isSet(opt_show) ? 12000 : 4000;     // leave time to evaluate the orbitals
        QTimer::singleShot(delay, &window, [&captured, image]() {
            captured->grab().save(image);
            QApplication::quit();
        });
    }

    return app.exec();
}
