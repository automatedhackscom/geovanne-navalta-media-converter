#include "mainwindow.hpp"
#include <QApplication>
#include <QIcon>
int main(int argc,char*argv[]){
    QApplication app(argc,argv);
    QCoreApplication::setOrganizationName("Geo");
    QCoreApplication::setApplicationName("GeoMediaConverter");
    QCoreApplication::setApplicationVersion("2.0.4");
    QApplication::setWindowIcon(QIcon(":/assets/app.png"));
    geo::MainWindow window;window.show();return app.exec();
}
