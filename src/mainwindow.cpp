#include "mainwindow.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QVariant>
#include <QKeySequence>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollArea>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QUrl>
#include <QFrame>
#include <QStatusBar>
#include <QShortcut>
#include <QPixmap>
#include <QFont>
#include <QBrush>
#include <QColor>
#include <algorithm>
#include <cmath>
#include <set>
namespace geo {
namespace {
QString q(const std::string&s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
std::string str(const QString&s){auto b=s.toUtf8();return {b.constData(),static_cast<size_t>(b.size())};}
fs::path fp(const QString&s){return path8(str(s));}
QString qp(const fs::path&p){return q(utf8(p));}
QLabel* label(const QString& text,const char* name=nullptr){auto* l=new QLabel(text);if(name)l->setObjectName(QString::fromLatin1(name));return l;}
QPushButton* button(const QString& text,const char* name=nullptr){auto*b=new QPushButton(text);if(name)b->setObjectName(QString::fromLatin1(name));return b;}
QComboBox* combo(const QStringList& items){auto*b=new QComboBox;b->addItems(items);return b;}
QSpinBox* spin(int min,int max,int value){auto*b=new QSpinBox;b->setRange(min,max);b->setValue(value);return b;}
QDoubleSpinBox* decimal(int min,int max,double value,int places){auto*b=new QDoubleSpinBox;b->setRange(min,max);b->setDecimals(places);b->setValue(value);return b;}
QFrame* panel(QVBoxLayout*& layout){auto*f=new QFrame;f->setObjectName("panel");layout=new QVBoxLayout(f);layout->setContentsMargins(16,16,16,16);layout->setSpacing(10);return f;}
void field(QVBoxLayout* layout,const QString& text,QWidget*w){layout->addWidget(label(text,"fieldLabel"));layout->addWidget(w);}
void section(QVBoxLayout* layout,const QString& title){auto*l=label(title,"sectionLabel");layout->addSpacing(6);layout->addWidget(l);}
void choices(QComboBox* box,const QString& value){int i=box->findText(value);if(i>=0)box->setCurrentIndex(i);}
QString canonicalKey(const QString& f){QFileInfo info(f);auto canon=info.canonicalFilePath();if(canon.isEmpty())canon=info.absoluteFilePath();
#ifdef _WIN32
    canon=canon.toCaseFolded();
#endif
    return QDir::cleanPath(canon);
}
}
MainWindow::MainWindow(){
    setWindowTitle("Geo Media Converter v2.0.4");
    setWindowIcon(QIcon(":/assets/app.png"));resize(1360,840);setMinimumSize(1060,680);setAcceptDrops(true);
    auto config=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(config);prefs_=std::make_unique<QSettings>(config+"/settings.ini",QSettings::IniFormat);
    build();styleUi();loadPreferences();refreshCodecs();refreshMode();checkTools();
    auto* timer=new QTimer(this);connect(timer,&QTimer::timeout,this,[this]{drain();});timer->start(85);
    auto* shortcut=new QShortcut(QKeySequence("Ctrl+O"),this);connect(shortcut,&QShortcut::activated,this,[this]{addFiles();});
}
MainWindow::~MainWindow(){cancel_=true;stopAfter_=true;if(coordinator_.joinable())coordinator_.join();}
void MainWindow::styleUi(){
    qApp->setStyle("Fusion");qApp->setFont(QFont("Segoe UI",10));
    setStyleSheet(R"QSS(
        QMainWindow, QWidget#root { background:#0a1220; color:#e7effb; }
        QWidget { color:#e7effb; font-size:13px; }
        QFrame#panel {background:#141f30; border:1px solid #27374b; border-radius:13px;}
        QLabel#headline {font-size:26px;font-weight:700;color:#f2f6ff;}
        QLabel#subtitle {font-size:12px;color:#99abc5;}
        QLabel#device {color:#73ebcc;background:#142e35;border:1px solid #24574e;border-radius:10px;padding:8px 12px;font-weight:600;}
        QLabel#sectionLabel {font-size:15px;font-weight:700;color:#f1f6ff;padding:2px 0;}
        QLabel#fieldLabel {font-size:12px;color:#9dafc8;}
        QLabel#muted {color:#96a8c2;font-size:12px;}
        QLabel#active {font-weight:600;color:#deebfb;}
        QPushButton {background:#24334a;border:1px solid #354760;border-radius:7px;padding:8px 12px;font-weight:600;}
        QPushButton:hover {background:#30465e;border-color:#6099b3;}
        QPushButton:pressed {background:#1d2d42;}
        QPushButton:disabled {background:#172335;color:#66788d;border-color:#27384a;}
        QPushButton#primary {background:#4cdbc0;border:1px solid #4cdbc0;color:#073029;font-weight:700;}
        QPushButton#primary:hover {background:#7ce9d2;}
        QPushButton#primary:disabled {background:#254b4b;color:#708e94;border-color:#254b4b;}
        QPushButton#danger {background:#382637;color:#ff9fac;border-color:#693645;}
        QPushButton#danger:disabled {background:#1f2635;color:#6b7386;border-color:#283547;}
        QComboBox,QSpinBox,QDoubleSpinBox,QLineEdit {background:#0e192a;border:1px solid #30445c;border-radius:6px;padding:7px;selection-background-color:#327b83;color:#e4edf8;}
        QComboBox:hover,QSpinBox:hover,QDoubleSpinBox:hover,QLineEdit:hover {border-color:#4b8ca1;}
        QComboBox QAbstractItemView {background:#1b293c;color:#e7effb;selection-background-color:#29656e;border:1px solid #3a4b61;}
        QCheckBox {spacing:8px;color:#c5d4e8;padding:3px;}
        QCheckBox::indicator {width:16px;height:16px;background:#101b2b;border:1px solid #405876;border-radius:4px;}
        QCheckBox::indicator:checked {background:#4cdbc0;border-color:#4cdbc0;}
        QScrollArea {background:transparent;border:0;}
        QScrollBar:vertical {background:#141f30;width:11px;margin:0;}
        QScrollBar::handle:vertical {background:#3e516b;border-radius:5px;min-height:25px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
        QScrollBar:horizontal {background:#141f30;height:10px;}
        QScrollBar::handle:horizontal {background:#3e516b;min-width:30px;border-radius:4px;}
        QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal {width:0;}
        QTableWidget {background:#111b2a;alternate-background-color:#162233;border:1px solid #26384c;border-radius:7px;gridline-color:#243749;selection-background-color:#24556c;color:#e6eefb;}
        QHeaderView::section {background:#1e2e43;color:#9cafca;border:0;border-right:1px solid #2a3b51;padding:9px;font-size:11px;font-weight:700;}
        QPlainTextEdit {background:#0c1624;border:1px solid #273c51;border-radius:7px;color:#a5bdd4;selection-background-color:#34777f;}
        QProgressBar {background:#0e1928;border:1px solid #27384a;border-radius:5px;text-align:center;height:14px;color:#e7effb;}
        QProgressBar::chunk {background:#4adac0;border-radius:4px;}
        QProgressBar#overall::chunk {background:#689cfa;}
        QTabWidget::pane {border:1px solid #2e3c51;border-radius:7px;background:#141f30;}
        QTabBar::tab {background:#1d2b3e;color:#96abc4;padding:9px 18px;border-top-left-radius:7px;border-top-right-radius:7px;}
        QTabBar::tab:selected {background:#273d4f;color:#75e8d2;}
        QSplitter::handle {background:#0a1220;}
        QStatusBar {background:#0a1220;color:#9dafc8;}
    )QSS");
}
void MainWindow::build(){
    auto* root=new QWidget;root->setObjectName("root");setCentralWidget(root);
    auto* main=new QVBoxLayout(root);main->setContentsMargins(21,18,21,12);main->setSpacing(14);
    auto* header=new QHBoxLayout;auto* logo=new QLabel;logo->setPixmap(QPixmap(":/assets/app.png").scaled(64,64,Qt::KeepAspectRatio,Qt::SmoothTransformation));header->addWidget(logo);
    auto* titles=new QVBoxLayout;titles->setSpacing(2);titles->addWidget(label("Geo Media Converter","headline"));
    titles->addWidget(label("Native media studio  /  GPU acceleration  /  Intelligent compression","subtitle"));
    header->addLayout(titles,1);device_=label("FFmpeg not checked","device");header->addWidget(device_,0,Qt::AlignVCenter);main->addLayout(header);
    auto* splitter=new QSplitter(Qt::Horizontal);splitter->setChildrenCollapsible(false);splitter->setHandleWidth(12);main->addWidget(splitter,1);
    QVBoxLayout* left;auto* leftPanel=panel(left);splitter->addWidget(leftPanel);
    auto* titleRow=new QHBoxLayout;titleRow->addWidget(label("Conversion queue","sectionLabel"),1);
    summary_=label("0 files · 0 completed","muted");titleRow->addWidget(summary_);left->addLayout(titleRow);
    auto* toolbar=new QHBoxLayout;files_=button("+ Add files");folder_=button("Add folder");remove_=button("Remove");clear_=button("Clear");
    for(auto*b:{files_,folder_,remove_,clear_})toolbar->addWidget(b);toolbar->addStretch();left->addLayout(toolbar);
    auto* dropHint=label("Drop media files or folders here · Ctrl+O to browse","muted");left->addWidget(dropHint);
    table_=new QTableWidget(0,6);table_->setHorizontalHeaderLabels({"FILE","SOURCE","MEDIA","STATUS","PROGRESS","RESULT"});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);table_->setAlternatingRowColors(true);table_->setShowGrid(false);
    table_->verticalHeader()->setVisible(false);table_->verticalHeader()->setDefaultSectionSize(35);
    auto* h=table_->horizontalHeader();h->setSectionResizeMode(0,QHeaderView::Stretch);for(int i=1;i<6;++i)h->setSectionResizeMode(i,QHeaderView::Interactive);
    table_->setColumnWidth(1,85);table_->setColumnWidth(2,126);table_->setColumnWidth(3,102);table_->setColumnWidth(4,82);table_->setColumnWidth(5,145);
    table_->setAcceptDrops(false);left->addWidget(table_,1);
    auto* tabs=new QTabWidget;auto* progressPage=new QWidget;auto* progressLayout=new QVBoxLayout(progressPage);
    progressLayout->setContentsMargins(12,10,12,10);progressLayout->setSpacing(8);
    active_=label("No active conversion","active");details_=label("Speed — · ETA — · Encoder —","muted");
    activeProgress_=new QProgressBar;activeProgress_->setRange(0,1000);activeProgress_->setTextVisible(false);
    batchProgress_=new QProgressBar;batchProgress_->setObjectName("overall");batchProgress_->setRange(0,1000);batchProgress_->setTextVisible(false);
    progressLayout->addWidget(active_);progressLayout->addWidget(activeProgress_);progressLayout->addWidget(details_);
    progressLayout->addWidget(label("Overall batch","fieldLabel"));progressLayout->addWidget(batchProgress_);
    tabs->addTab(progressPage,"Live progress");log_=new QPlainTextEdit;log_->setReadOnly(true);log_->setMaximumBlockCount(3000);log_->setFont(QFont("Consolas",10));tabs->addTab(log_,"Activity log");
    tabs->setMinimumHeight(165);tabs->setMaximumHeight(205);left->addWidget(tabs);
    auto* action=new QHBoxLayout;start_=button("Start batch","primary");cancelButton_=button("Cancel","danger");stop_=button("Stop after files");export_=button("Export ZIP");auto* open=button("Open output");
    action->addWidget(start_);action->addWidget(cancelButton_);action->addWidget(stop_);action->addStretch();action->addWidget(open);action->addWidget(export_);left->addLayout(action);
    QVBoxLayout* right;auto* rightPanel=panel(right);splitter->addWidget(rightPanel);rightPanel->setMinimumWidth(348);
    right->addWidget(label("Output settings","sectionLabel"));
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);right->addWidget(scroll,1);
    settingsPanel_=new QWidget;auto* controls=new QVBoxLayout(settingsPanel_);controls->setContentsMargins(0,0,8,0);controls->setSpacing(6);scroll->setWidget(settingsPanel_);
    output_=combo({"MP4","MKV","MOV","WebM","AVI","MP3","M4A (AAC)","FLAC","WAV","OGG (Vorbis)","Opus","JPEG","PNG","WebP","BMP","TIFF","GIF (animated)"});
    codec_=combo({"H.264","H.265","AV1"});mode_=combo({"Quality","Target size","Remux"});hardware_=combo({"Auto GPU","NVIDIA","Intel","AMD","CPU only"});
    field(controls,"Output format",output_);field(controls,"Video codec",codec_);field(controls,"Conversion mode",mode_);field(controls,"Hardware encoder preference",hardware_);
    section(controls,"Quality and compression");
    profile_=combo({"Near-original","High quality","Balanced","Compact","Maximum compression","Custom"});profile_->setCurrentText("High quality");
    field(controls,"Compression profile",profile_);quality_=spin(0,51,20);audio_=spin(16,512,192);audio_->setSuffix(" kbps");
    auto* qualityRow=new QFormLayout;qualityRow->setLabelAlignment(Qt::AlignLeft);qualityRow->addRow(label("Quality / CRF","fieldLabel"),quality_);qualityRow->addRow(label("Audio bitrate","fieldLabel"),audio_);controls->addLayout(qualityRow);
    preset_=combo({"slow","medium","fast","veryfast"});preset_->setCurrentText("medium");field(controls,"CPU preset",preset_);
    height_=combo({"0","2160","1440","1080","720","480","360"});fps_=combo({"0","60","30","25","24","15"});
    auto* dimensions=new QFormLayout;dimensions->addRow(label("Max height (0 = original)","fieldLabel"),height_);dimensions->addRow(label("Max FPS (0 = original)","fieldLabel"),fps_);controls->addLayout(dimensions);
    section(controls,"Target-size compression");
    reduction_=decimal(0,99,30,1);reduction_->setSuffix(" %");target_=decimal(0,10000000,0,2);target_->setSuffix(" MiB");
    attempts_=spin(1,6,3);auto* targetForm=new QFormLayout;targetForm->addRow(label("Reduce by","fieldLabel"),reduction_);targetForm->addRow(label("Maximum file size","fieldLabel"),target_);targetForm->addRow(label("Attempts / encoder","fieldLabel"),attempts_);controls->addLayout(targetForm);
    twoPass_=new QCheckBox("CPU two-pass (H.264 / VP9 / AOM)");twoPass_->setChecked(true);strict_=new QCheckBox("Reject outputs exceeding target");strict_->setChecked(true);
    mute_=new QCheckBox("Remove audio from video");metadata_=new QCheckBox("Preserve metadata where supported");metadata_->setChecked(true);
    for(auto*c:{twoPass_,strict_,mute_,metadata_})controls->addWidget(c);
    section(controls,"Batch and destination");
    parallel_=spin(1,4,1);field(controls,"Simultaneous conversions (1–4)",parallel_);
    sameFolder_=new QCheckBox("Save beside original file");controls->addWidget(sameFolder_);
    auto folderInput=[&](const QString& text,QLineEdit*& input){
        controls->addWidget(label(text,"fieldLabel"));auto* row=new QHBoxLayout;input=new QLineEdit;auto*b=button("…");b->setFixedWidth(40);row->addWidget(input,1);row->addWidget(b);controls->addLayout(row);connect(b,&QPushButton::clicked,this,[this,input]{pickFolder(input);});
    };
    folderInput("Output destination",outputFolder_);section(controls,"Native engine");
    folderInput("Optional FFmpeg bin folder",ffmpegFolder_);
    diagnostics_=button("Test GPU & FFmpeg");controls->addWidget(diagnostics_);auto* save=button("Save preferences");controls->addWidget(save);controls->addStretch();
    splitter->setStretchFactor(0,1);splitter->setStretchFactor(1,0);splitter->setSizes({930,355});
    status_=label("Ready · add media files","muted");auto* footer=new QHBoxLayout;footer->addWidget(status_,1);footer->addWidget(label("LOCAL PROCESSING  ·  ORIGINALS PROTECTED  ·  C++20","muted"));main->addLayout(footer);
    connect(files_,&QPushButton::clicked,this,[this]{addFiles();});connect(folder_,&QPushButton::clicked,this,[this]{addFolder();});
    connect(remove_,&QPushButton::clicked,this,[this]{removeSelected();});connect(clear_,&QPushButton::clicked,this,[this]{clearQueue();});
    connect(start_,&QPushButton::clicked,this,[this]{start();});connect(cancelButton_,&QPushButton::clicked,this,[this]{cancel_=true;status_->setText("Cancelling active processes…");});
    connect(stop_,&QPushButton::clicked,this,[this]{stopAfter_=true;status_->setText("Stopping after active files…");});
    connect(export_,&QPushButton::clicked,this,[this]{zip();});connect(open,&QPushButton::clicked,this,[this]{openOutput();});
    connect(diagnostics_,&QPushButton::clicked,this,[this]{diagnose();});connect(save,&QPushButton::clicked,this,[this]{savePreferences();status_->setText("Preferences saved");});
    connect(output_,&QComboBox::currentTextChanged,this,[this]{refreshCodecs();refreshMode();});
    connect(mode_,&QComboBox::currentTextChanged,this,[this]{refreshMode();});
    connect(profile_,&QComboBox::currentTextChanged,this,[this]{applyProfile();});
    connect(table_,&QTableWidget::cellDoubleClicked,this,[this](int row,int){openRow(row);});
    connect(ffmpegFolder_,&QLineEdit::editingFinished,this,[this]{checkTools();savePreferences();});
    connect(outputFolder_,&QLineEdit::editingFinished,this,[this]{savePreferences();});
    setBusy(false);
}
void MainWindow::loadPreferences(){
    auto get=[this](const char* k,const QVariant& d){return prefs_->value(QString::fromLatin1(k),d);};
    choices(output_,get("output","MP4").toString());refreshCodecs();choices(codec_,get("codec","H.264").toString());
    choices(mode_,get("mode","Quality").toString());choices(hardware_,get("hardware","Auto GPU").toString());
    choices(profile_,get("profile","High quality").toString());choices(preset_,get("preset","medium").toString());
    quality_->setValue(get("quality",20).toInt());audio_->setValue(get("audio",192).toInt());choices(height_,get("height","0").toString());choices(fps_,get("fps","0").toString());
    reduction_->setValue(get("reduction",30).toDouble());target_->setValue(get("target",0).toDouble());attempts_->setValue(get("attempts",3).toInt());parallel_->setValue(get("parallel",1).toInt());
    strict_->setChecked(get("strict",true).toBool());twoPass_->setChecked(get("twoPass",true).toBool());mute_->setChecked(get("mute",false).toBool());metadata_->setChecked(get("metadata",true).toBool());sameFolder_->setChecked(get("sameFolder",false).toBool());
    outputFolder_->setText(get("outputFolder",QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation).isEmpty()?QDir::homePath():QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).filePath("Geo Converted")).toString());ffmpegFolder_->setText(get("ffmpegFolder","").toString());
    auto geometry=prefs_->value("geometry").toByteArray();if(!geometry.isEmpty())restoreGeometry(geometry);
}
void MainWindow::savePreferences(){
    auto put=[this](const char*k,const QVariant& v){prefs_->setValue(QString::fromLatin1(k),v);};
    put("output",output_->currentText());put("codec",codec_->currentText());put("mode",mode_->currentText());put("hardware",hardware_->currentText());
    put("profile",profile_->currentText());put("preset",preset_->currentText());put("quality",quality_->value());put("audio",audio_->value());put("height",height_->currentText());put("fps",fps_->currentText());
    put("reduction",reduction_->value());put("target",target_->value());put("attempts",attempts_->value());put("parallel",parallel_->value());
    put("strict",strict_->isChecked());put("twoPass",twoPass_->isChecked());put("mute",mute_->isChecked());put("metadata",metadata_->isChecked());put("sameFolder",sameFolder_->isChecked());
    put("outputFolder",outputFolder_->text());put("ffmpegFolder",ffmpegFolder_->text());put("geometry",saveGeometry());prefs_->sync();
}
void MainWindow::refreshCodecs(){
    auto f=str(output_->currentText());auto old=codec_->currentText();codec_->clear();
    if(isVideo(f)){for(auto& c:compatibility().at(f))codec_->addItem(q(c));choices(codec_,old);}
    else{codec_->addItem("Not applicable");mode_->setCurrentText("Quality");}
}
void MainWindow::refreshMode(){
    mode_->setToolTip("Remux copies compatible streams; otherwise re-encodes using selected codec and quality.");
    bool v=isVideo(str(output_->currentText()));bool target=v&&mode_->currentText()=="Target size";bool remux=v&&mode_->currentText()=="Remux";
    if(remux){height_->setCurrentText("0");fps_->setCurrentText("0");}
    mode_->setEnabled(v);hardware_->setEnabled(v);codec_->setEnabled(v);
    quality_->setEnabled(true);preset_->setEnabled(v);height_->setEnabled(!remux);fps_->setEnabled(!remux);
    reduction_->setEnabled(target);target_->setEnabled(target);attempts_->setEnabled(target);twoPass_->setEnabled(target);strict_->setEnabled(target);
    mute_->setEnabled(v);
}
void MainWindow::applyProfile(){
    auto s=profile_->currentText();if(s=="Near-original"){quality_->setValue(17);preset_->setCurrentText("slow");audio_->setValue(256);}
    else if(s=="High quality"){quality_->setValue(20);preset_->setCurrentText("medium");audio_->setValue(192);}
    else if(s=="Balanced"){quality_->setValue(23);preset_->setCurrentText("medium");audio_->setValue(160);}
    else if(s=="Compact"){quality_->setValue(28);preset_->setCurrentText("fast");audio_->setValue(128);}
    else if(s=="Maximum compression"){quality_->setValue(32);preset_->setCurrentText("slow");audio_->setValue(96);}
}
Settings MainWindow::settings()const{
    Settings s;s.output=str(output_->currentText());s.codec=str(codec_->currentText());s.mode=str(mode_->currentText());s.hardware=str(hardware_->currentText());s.preset=str(preset_->currentText());
    s.quality=quality_->value();s.height=height_->currentText().toInt();s.fps=fps_->currentText().toDouble();s.audioKbps=audio_->value();s.attempts=attempts_->value();
    s.reduction=reduction_->value();s.targetMiB=target_->value();s.strict=strict_->isChecked();s.twoPass=twoPass_->isChecked();s.mute=mute_->isChecked();s.metadata=metadata_->isChecked();s.sameFolder=sameFolder_->isChecked();s.outputFolder=fp(outputFolder_->text().trimmed());
    validate(s);return s;
}
Tools MainWindow::tools()const{return findTools(fp(ffmpegFolder_->text().trimmed()),fp(QCoreApplication::applicationDirPath()));}
void MainWindow::checkTools(){try{auto t=tools();device_->setText("FFmpeg ready");log("Engine: "+utf8(t.ffmpeg));log("FFprobe: "+utf8(t.ffprobe));}catch(const std::exception& e){device_->setText("FFmpeg missing");log(e.what());}}
void MainWindow::pickFolder(QLineEdit* edit){auto p=QFileDialog::getExistingDirectory(this,"Select folder",edit->text());if(!p.isEmpty()){edit->setText(p);savePreferences();if(edit==ffmpegFolder_)checkTools();}}
void MainWindow::addPaths(const QStringList& list){
    if(busy_)return;std::set<QString> keys;for(const auto& j:jobs_)keys.insert(canonicalKey(qp(j.path)));
    int count=0;
    auto addOne=[&](const QString& p){
        QFileInfo info(p);if(!info.isFile())return;auto key=canonicalKey(p);if(!keys.insert(key).second)return;
        fs::path path=fp(info.absoluteFilePath());int row=table_->rowCount();table_->insertRow(row);
        QStringList values{info.fileName(),q(bytes(static_cast<uintmax_t>(std::max<qint64>(0,info.size())))),"—","Queued","0%","—"};
        for(int c=0;c<6;++c){auto* item=new QTableWidgetItem(values[c]);if(c==0)item->setToolTip(info.absoluteFilePath());table_->setItem(row,c,item);}
        jobs_.push_back({path,{},"Queued",0});++count;
    };
    for(auto&p:list){QFileInfo info(p);if(info.isDir()){
        QDirIterator it(info.absoluteFilePath(),QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){auto f=it.next();if(supportedInput(fp(f))&&!QFileInfo(f).fileName().startsWith(".geo-")&&!QFileInfo(f).completeBaseName().contains("_converted"))addOne(f);}
    }else addOne(p);}
    updateSummary();status_->setText(QString("Added %1 file(s)").arg(count));
}
void MainWindow::addFiles(){if(!busy_)addPaths(QFileDialog::getOpenFileNames(this,"Select media",{},"Media files (*.mp4 *.mkv *.mov *.webm *.avi *.m4v *.mpg *.mpeg *.wmv *.flv *.ts *.mts *.m2ts *.3gp *.mp3 *.wav *.flac *.m4a *.aac *.ogg *.opus *.wma *.aiff *.png *.jpg *.jpeg *.webp *.gif *.tiff *.bmp);;All files (*)"));}
void MainWindow::addFolder(){if(!busy_){auto dir=QFileDialog::getExistingDirectory(this,"Add folder including subfolders");if(!dir.isEmpty())addPaths({dir});}}
void MainWindow::removeSelected(){
    if(busy_)return;std::set<int,std::greater<int>> rows;for(auto* item:table_->selectedItems())rows.insert(item->row());
    for(int r:rows){jobs_.erase(jobs_.begin()+r);table_->removeRow(r);}updateSummary();
}
void MainWindow::clearQueue(){if(!busy_){jobs_.clear();results_.clear();table_->setRowCount(0);updateSummary();batchProgress_->setValue(0);activeProgress_->setValue(0);}}
void MainWindow::updateSummary(){int count=0;for(auto&j:jobs_)if(j.state=="Done"||j.state=="Warning")++count;summary_->setText(QString("%1 files · %2 completed").arg(static_cast<qulonglong>(jobs_.size())).arg(count));}
void MainWindow::setRow(int row,const QString& state,const QString& media){
    if(row<0||static_cast<size_t>(row)>=jobs_.size())return;jobs_[row].state=state;table_->item(row,3)->setText(state);
    if(!media.isEmpty())table_->item(row,2)->setText(media);
    QColor color=state=="Done"?QColor("#62e7bd"):state=="Warning"?QColor("#fbd380"):state=="Failed"?QColor("#ff8193"):QColor("#cbd9ec");
    table_->item(row,3)->setForeground(QBrush(color));updateSummary();
}
void MainWindow::updateProgress(int row,const Progress& p){
    if(row<0||static_cast<size_t>(row)>=jobs_.size())return;jobs_[row].percent=std::max(0.,p.percent);
    table_->item(row,4)->setText(p.percent<0?QString("…"):QString::number(p.percent,'f',1)+"%");
    active_->setText(qp(jobs_[row].path.filename()));activeProgress_->setRange(0,p.percent<0?0:1000);if(p.percent>=0)activeProgress_->setValue(static_cast<int>(std::clamp(p.percent,0.,100.)*10));
    details_->setText(QString("Speed %1× · ETA %2 · Elapsed %3 · %4").arg(p.speed,0,'f',2).arg(q(timeText(p.eta))).arg(q(timeText(p.elapsed))).arg(q(p.stage)));
    double sum=0;for(int i:scheduled_)sum+=jobs_[i].percent;if(!scheduled_.empty())batchProgress_->setValue(static_cast<int>(sum*10/scheduled_.size()));
}
void MainWindow::updateResult(int row,const Result& r,uintmax_t original){
    jobs_[row].output=r.output;jobs_[row].percent=100;results_.push_back(r.output);
    double saved=(1-static_cast<double>(r.size)/std::max<uintmax_t>(1,original))*100;
    table_->item(row,5)->setText(q(bytes(r.size))+QString(" (%1% saved)").arg(saved,0,'f',1));
    table_->item(row,5)->setToolTip(qp(r.output));table_->item(row,4)->setText("100%");
    setRow(row,r.warnings.empty()?"Done":"Warning");
    log("Saved "+utf8(r.output)+" | "+r.encoder+" | "+std::to_string(saved)+"% saved");
    for(auto& w:r.warnings)log("Warning: "+w);
}
void MainWindow::log(const std::string& s){log_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss")+"  "+q(s));}
void MainWindow::post(std::function<void()> fn){std::lock_guard guard(eventsMutex_);events_.push_back(std::move(fn));}
void MainWindow::drain(){
    std::deque<std::function<void()>> pending;{std::lock_guard guard(eventsMutex_);pending.swap(events_);}
    for(auto& f:pending)f();
}
void MainWindow::setBusy(bool value,bool batch){
    busy_=value;batch_=batch&&value;
    for(auto*b:{files_,folder_,remove_,clear_,start_,export_,diagnostics_})b->setEnabled(!value);
    settingsPanel_->setEnabled(!value);cancelButton_->setEnabled(value);stop_->setEnabled(batch_);if(!value)refreshMode();
}
void MainWindow::finish(const QString& s){
    if(coordinator_.joinable())coordinator_.join();setBusy(false);activeProgress_->setRange(0,1000);status_->setText(s);active_->setText("Idle");updateSummary();if(closing_)QTimer::singleShot(0,this,[this]{close();});
}
void MainWindow::start(){
    if(busy_)return;Settings s;Tools t;
    try{s=settings();t=tools();}catch(const std::exception&e){QMessageBox::warning(this,"Configuration",q(e.what()));return;}
    std::vector<std::pair<int,fs::path>> jobs;scheduled_.clear();
    for(int i=0;i<static_cast<int>(jobs_.size());++i)if(jobs_[i].state!="Done"&&jobs_[i].state!="Warning"){
        jobs.emplace_back(i,jobs_[i].path);scheduled_.push_back(i);jobs_[i].percent=0;table_->item(i,4)->setText("0%");setRow(i,"Queued");
    }
    if(jobs.empty()){QMessageBox::information(this,"Queue","Add new media or re-add a completed file.");return;}
    savePreferences();cancel_=false;stopAfter_=false;setBusy(true,true);batchProgress_->setValue(0);activeProgress_->setValue(0);
    int workers=std::min(parallel_->value(),static_cast<int>(jobs.size()));status_->setText(QString("Processing with %1 worker(s)").arg(workers));
    coordinator_=std::thread([this,s,t,jobs=std::move(jobs),workers]{
        std::atomic_size_t next{0};std::atomic_int completed{0},failed{0};std::vector<std::jthread> pool;
        auto worker=[&]{
            Engine e(t,&cancel_,[this](const std::string& l){post([this,l]{log(l);});});
            while(!cancel_.load()&&!stopAfter_.load()){
                size_t i=next.fetch_add(1);if(i>=jobs.size())break;
                auto [row,path]=jobs[i];post([this,row]{setRow(row,"Analyzing");});
                try{
                    auto m=e.probe(path,[this,row](const Progress& p){post([this,row,p]{updateProgress(row,p);});});QString media=(m.video()?QString("%1×%2 · ").arg(m.width).arg(m.height):QString())+q(timeText(m.duration));
                    post([this,row,media]{setRow(row,"Encoding",media);});
                    auto r=e.convert(m,s,[this,row](const Progress& p){post([this,row,p]{updateProgress(row,p);});});
                    post([this,row,r,size=m.size]{updateResult(row,r,size);});++completed;
                }catch(const Cancelled&){post([this,row]{setRow(row,"Cancelled");});break;}
                catch(const std::exception& ex){std::string msg=utf8(path.filename())+": "+ex.what();post([this,row,msg]{setRow(row,"Failed");log(msg);jobs_[row].percent=100;});++failed;}
            }
        };
        try{for(int i=0;i<workers;++i)pool.emplace_back(worker);for(auto& thread:pool)if(thread.joinable())thread.join();}
        catch(const std::exception& e){cancel_=true;for(auto& thread:pool)if(thread.joinable())thread.join();std::string msg=e.what();post([this,msg]{log(msg);});}
        bool stopped=cancel_.load()||stopAfter_.load();
        QString message=QString("%1 completed · %2 failed%3").arg(completed.load()).arg(failed.load()).arg(stopped?" · stopped":"");
        post([this,message,stopped]{if(!stopped)batchProgress_->setValue(1000);finish(message);});
    });
}
void MainWindow::diagnose(){
    if(busy_)return;Tools t;try{t=tools();}catch(const std::exception&e){QMessageBox::warning(this,"FFmpeg",q(e.what()));return;}
    cancel_=false;stopAfter_=false;setBusy(true);status_->setText("Testing actual GPU encoders…");
    coordinator_=std::thread([this,t]{try{
        Engine e(t,&cancel_,[this](const std::string& l){post([this,l]{log(l);});});
        auto found=e.diagnostics();QStringList usable;for(auto&[name,ok]:found)if(ok)usable<<q(name);
        post([this,usable]{device_->setText(usable.isEmpty()?"CPU fallback ready":QString("%1 GPU encoders ready").arg(static_cast<qlonglong>(usable.size())));finish(usable.isEmpty()?"GPU unavailable · CPU fallback available":"GPU tests complete · see Activity log");});
    }catch(const std::exception&e){std::string msg=e.what();post([this,msg]{log(msg);finish("Diagnostics stopped or failed");});}});
}
void MainWindow::zip(){
    if(busy_)return;std::vector<fs::path> available;std::set<fs::path> distinct;for(auto&f:results_)if(fs::is_regular_file(f)&&distinct.insert(f).second)available.push_back(f);
    if(available.empty()){QMessageBox::information(this,"ZIP export","No successful outputs in this session.");return;}
    auto name=QFileDialog::getSaveFileName(this,"Save converted media archive",QDir::homePath()+"/Geo_Converted_Files.zip","ZIP archive (*.zip)",nullptr,QFileDialog::DontConfirmOverwrite);
    if(name.isEmpty())return;if(!name.endsWith(".zip",Qt::CaseInsensitive))name+=".zip";
    if(QFileInfo::exists(name)){QMessageBox::warning(this,"ZIP export","Choose a new filename; existing files will not be overwritten.");return;}
    cancel_=false;setBusy(true);status_->setText("Exporting ZIP64 archive…");active_->setText("ZIP export");
    coordinator_=std::thread([this,path=fp(name),available=std::move(available)]{
        try{
            exportZip(path,available,&cancel_,[this,last=-1](double p)mutable{int step=static_cast<int>(p);if(step!=last){last=step;post([this,p]{activeProgress_->setValue(static_cast<int>(p*10));});}});
            post([this,path]{log("ZIP saved: "+utf8(path));finish("ZIP archive saved");});
        }catch(const std::exception&e){std::string msg=e.what();post([this,msg]{log(msg);finish("ZIP export cancelled or failed");});}
    });
}
void MainWindow::openOutput(){
    fs::path path=results_.empty()?fp(outputFolder_->text()):results_.back().parent_path();
    if(path.empty())return;std::error_code ec;fs::create_directories(path,ec);
    if(!ec)QDesktopServices::openUrl(QUrl::fromLocalFile(qp(path)));
    else QMessageBox::warning(this,"Output folder",q(ec.message()));
}
void MainWindow::openRow(int r){if(r>=0&&static_cast<size_t>(r)<jobs_.size()&&!jobs_[r].output.empty())QDesktopServices::openUrl(QUrl::fromLocalFile(qp(jobs_[r].output)));}
void MainWindow::dragEnterEvent(QDragEnterEvent* event){if(!busy_&&event->mimeData()->hasUrls())event->acceptProposedAction();}
void MainWindow::dropEvent(QDropEvent* event){if(busy_)return;QStringList paths;for(auto&u:event->mimeData()->urls())if(u.isLocalFile())paths<<u.toLocalFile();addPaths(paths);event->acceptProposedAction();}
void MainWindow::closeEvent(QCloseEvent* event){
    if(busy_){event->ignore();if(!closing_&&QMessageBox::question(this,"Active operation","Cancel active operation and exit after cleanup?")==QMessageBox::Yes){closing_=true;cancel_=true;stopAfter_=true;status_->setText("Cleaning up before exit…");}return;}
    savePreferences();event->accept();
}
}
