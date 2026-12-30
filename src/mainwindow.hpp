#pragma once
#include "engine.hpp"
#include "zip.hpp"
#include <QMainWindow>
#include <QStringList>
#include <QSettings>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QTableWidget>
#include <QPushButton>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QLabel>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QCloseEvent>
#include <QTimer>
#include <QWidget>
#include <QVBoxLayout>
#include <QFormLayout>
#include <memory>
#include <mutex>
#include <deque>
#include <thread>
namespace geo {
class MainWindow final:public QMainWindow {
    struct Job{fs::path path,output;QString state="Queued";double percent=0;};
    std::vector<Job> jobs_;
    std::vector<fs::path> results_;
    std::vector<int> scheduled_;
    std::unique_ptr<QSettings> prefs_;
    std::thread coordinator_;
    std::atomic_bool cancel_{false},stopAfter_{false};
    std::mutex eventsMutex_;
    std::deque<std::function<void()>> events_;
    bool busy_=false,closing_=false,batch_=false;
    QTableWidget* table_;QPlainTextEdit* log_;
    QLabel *device_,*summary_,*active_,*details_,*status_;
    QProgressBar *batchProgress_,*activeProgress_;
    QPushButton *start_,*cancelButton_,*stop_,*files_,*folder_,*remove_,*clear_,*export_,*diagnostics_;
    QWidget* settingsPanel_;
    QComboBox *output_,*codec_,*mode_,*hardware_,*profile_,*preset_,*height_,*fps_;
    QSpinBox *quality_,*audio_,*attempts_,*parallel_;
    QDoubleSpinBox *reduction_,*target_;
    QCheckBox *strict_,*twoPass_,*mute_,*metadata_,*sameFolder_;
    QLineEdit *outputFolder_,*ffmpegFolder_;
    void build();
    void styleUi();
    void loadPreferences();
    void savePreferences();
    void refreshCodecs();
    void refreshMode();
    void applyProfile();
    Settings settings()const;
    Tools tools()const;
    void checkTools();
    void addPaths(const QStringList&);
    void addFiles();
    void addFolder();
    void removeSelected();
    void clearQueue();
    void updateSummary();
    void setRow(int,const QString&,const QString& media={});
    void updateProgress(int,const Progress&);
    void updateResult(int,const Result&,uintmax_t sourceSize);
    void log(const std::string&);
    void post(std::function<void()>);
    void drain();
    void setBusy(bool active,bool batch=false);
    void finish(const QString&);
    void start();
    void diagnose();
    void zip();
    void openOutput();
    void openRow(int);
    void pickFolder(QLineEdit*);
protected:
    void dragEnterEvent(QDragEnterEvent*)override;
    void dropEvent(QDropEvent*)override;
    void closeEvent(QCloseEvent*)override;
public:
    MainWindow();
    ~MainWindow()override;
};
}
