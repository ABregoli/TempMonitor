// TempMonitor - monitoraggio temperature del computer
// GUI FLTK, storico in memoria, log CSV manuale / programmato / su trigger.
#include "core/Monitor.h"
#include "gui/MainWindow.h"

#include <FL/Fl.H>

int main(int argc, char** argv)
{
    Fl::scheme("gtk+");
    Fl::visual(FL_DOUBLE | FL_INDEX);

    tmon::Monitor monitor;
    MainWindow win(monitor);
    win.loadSettings();
    monitor.start();

    win.show(argc, argv);
    int ret = Fl::run();

    monitor.stop();  // chiude l'eventuale file di log aperto
    return ret;
}
