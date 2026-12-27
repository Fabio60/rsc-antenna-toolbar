#include <QtWidgets>
#include <array>
#ifdef Q_OS_MAC
#include <ApplicationServices/ApplicationServices.h>
#endif
static QRect aetherWindow(){
#ifdef Q_OS_MAC
 if(!AXIsProcessTrusted()) return {};
 auto list=CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,kCGNullWindowID);
 if(!list) return {};
 QRect best;
 for(CFIndex i=0;i<CFArrayGetCount(list);++i){
 auto d=(CFDictionaryRef)CFArrayGetValueAtIndex(list,i);
 auto name=(CFStringRef)CFDictionaryGetValue(d,kCGWindowOwnerName);
 if(!name || CFStringCompare(name,CFSTR("AetherSDR"),kCFCompareCaseInsensitive)!=kCFCompareEqualTo) continue;
 int layer=-1; auto l=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowLayer);if(l) CFNumberGetValue(l,kCFNumberIntType,&layer);
 if(layer!=0) continue;
 CGRect b{};auto bounds=(CFDictionaryRef)CFDictionaryGetValue(d,kCGWindowBounds);
 if(!bounds || !CGRectMakeWithDictionaryRepresentation(bounds,&b)) continue;
 QRect q(qRound(b.origin.x),qRound(b.origin.y),qRound(b.size.width),qRound(b.size.height));
 if(q.width()>600 && q.height()>300 && qint64(q.width())*q.height()>qint64(best.width())*best.height()) best=q;
 }
 CFRelease(list);return best;
#else
 return {};
#endif
}
class Toolbar : public QWidget {
 std::array<QWidget*,2> panels{};
 bool docking=false; bool hiddenByDock=false; bool closing=false;
 QSettings settings{"RSC","AntennaToolbar"};
public:
 Toolbar(){
 setWindowTitle("RSC Antenna Toolbar v0.3.1 — DEMO"); setWindowFlags(Qt::Window | Qt::FramelessWindowHint); setMinimumWidth(800);
 auto *root=new QVBoxLayout(this); root->setContentsMargins(5,3,5,3); root->setSpacing(3);
 auto *top=new QHBoxLayout; root->addLayout(top); auto *grip=new QLabel("RSC  Antenna Control  ·  v0.3.1"); grip->setStyleSheet("color:#58bfdc;font-weight:bold;"); grip->setCursor(Qt::SizeAllCursor); grip->installEventFilter(this); top->addWidget(grip);
 auto *station=new QComboBox; station->addItems({"STN 1","STN 2","STN 3"}); top->addWidget(station); top->addStretch();
 auto *demo=new QLabel("● DEMO / OFFLINE"); demo->setStyleSheet("color:#d5b66d"); top->addWidget(demo);
 auto *pin=new QPushButton("Pin"); pin->setCheckable(true); top->addWidget(pin);
 connect(pin,&QPushButton::toggled,this,[this](bool b){setWindowFlag(Qt::WindowStaysOnTopHint,b);show();});
 auto *single=new QPushButton("1 Radio"); single->setCheckable(true); top->addWidget(single); auto *dock=new QPushButton("Dock");dock->setCheckable(true);top->addWidget(dock); auto *timer=new QTimer(this);timer->setInterval(350); connect(timer,&QTimer::timeout,this,[this](){if(!docking||closing)return;auto q=aetherWindow();if(q.isEmpty()){if(isVisible()){hiddenByDock=true;hide();}return;}auto *scr=QGuiApplication::screenAt(q.center());if(!scr)scr=QGuiApplication::primaryScreen();auto a=scr->availableGeometry();int h=height();int y=q.bottom()+2;if(y+h>a.bottom()+1)y=q.bottom()-h+1;QRect target(q.x(),y,q.width(),h);if(geometry()!=target)setGeometry(target);if(hiddenByDock){hiddenByDock=false;show();}});connect(dock,&QPushButton::toggled,this,[this,dock,timer](bool b){if(b){
#ifdef Q_OS_MAC
 if(!AXIsProcessTrusted()){const void *keys[]={kAXTrustedCheckOptionPrompt};const void *vals[]={kCFBooleanTrue};auto opts=CFDictionaryCreate(kCFAllocatorDefault,keys,vals,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);AXIsProcessTrustedWithOptions(opts);CFRelease(opts);QMessageBox::information(this,"Auto Dock","Enable RSC Antenna Toolbar in macOS Privacy & Security > Accessibility, then click Dock again.");dock->setChecked(false);return;}
#endif
 if(aetherWindow().isEmpty()){QMessageBox::information(this,"Auto Dock","No visible AetherSDR window found.");dock->setChecked(false);return;}docking=true;timer->start();}else{docking=false;timer->stop();if(hiddenByDock){hiddenByDock=false;show();}}}); auto *menu=new QPushButton("⚙"); top->addWidget(menu); auto *m=new QMenu(menu); m->addAction("Fit screen width",this,[this](){auto a=screen()->availableGeometry();setGeometry(a.x(),a.bottom()-height()+1,a.width(),height());}); m->addAction("Restore compact width",this,[this](){resize(1050,height());}); menu->setMenu(m); auto *close=new QPushButton("×");top->addWidget(close);connect(close,&QPushButton::clicked,this,&QWidget::close);
 auto *row=new QHBoxLayout; root->addLayout(row); row->setSpacing(5);
 for(int r=0;r<2;r++){
 auto *p=new QFrame; panels[r]=p; p->setObjectName("panel"); row->addWidget(p,1);
 auto *v=new QVBoxLayout(p);v->setContentsMargins(4,2,4,2);v->setSpacing(2);
 auto *head=new QHBoxLayout;v->addLayout(head);auto *slice=new QPushButton; auto *sliceMenu=new QMenu(slice);
 slice->setMenu(sliceMenu);slice->setMinimumWidth(38);
 const QStringList letters{"A","B","C","D","E","F","G","H"};
 const QStringList colors{"#56b4ed","#e742de","#65d78c","#f5e522","#ee8d42","#aa8cf0","#8bd9df","#d1d6de"};
 auto select=[slice,letters,colors](int i){slice->setText(letters[i]+"  ▾");slice->setStyleSheet("QPushButton{background:"+colors[i]+";color:#10131f;font-weight:bold;padding:1px 5px;} QPushButton::menu-indicator{width:0px;image:none;}");};
 sliceMenu->setStyleSheet("QMenu{background:#101b29;color:#e3edf6;border:1px solid #365069;padding:3px;} QMenu::item{padding:5px 22px 5px 8px;min-width:65px;} QMenu::item:selected{background:#087eb7;color:white;}");
 auto *sliceGroup=new QActionGroup(sliceMenu);sliceGroup->setExclusive(true);
 for(int i=0;i<letters.size();++i){QPixmap swatch(12,12);swatch.fill(QColor(colors[i]));auto *action=sliceMenu->addAction(QIcon(swatch),"Slice "+letters[i]);action->setCheckable(true);sliceGroup->addAction(action);action->setChecked(i==(r?1:0));connect(action,&QAction::triggered,slice,[select,i](){select(i);});}
 select(r?1:0);head->addWidget(slice);
 head->addWidget(new QLabel(r?"R2  ·  21.200.000  USB":"R1  ·  3.833.400  USB"));head->addStretch();
 auto *lock=new QPushButton("LOCK");lock->setToolTip("Manual lock (demo)");lock->setCheckable(true);head->addWidget(lock);auto *ptt=new QPushButton("PTT TEST");ptt->setCheckable(true);ptt->hide(); auto *test=m->addAction(r?"Simulate PTT R2":"Simulate PTT R1");test->setCheckable(true);connect(test,&QAction::toggled,ptt,&QPushButton::setChecked);connect(ptt,&QPushButton::toggled,test,&QAction::setChecked);
 auto *status=new QLabel("READY");head->addWidget(status);
 auto *routes=new QWidget;v->addWidget(routes);auto *g=new QGridLayout(routes);g->setContentsMargins(0,0,0,0);g->setSpacing(2);
 for(int j=0;j<2;j++){auto *label=new QLabel(j?"RX":"TX");label->setStyleSheet(j?"color:#639fea;font-weight:bold;":"color:#f36a66;font-weight:bold;");g->addWidget(label,j,0);auto *group=new QButtonGroup(routes);group->setExclusive(true);QStringList names=r?(j?QStringList{"SAME TX","15m EU","15m NA","15m SA","15m AS"}:QStringList{"15m EU","15m NA","15m SA","15m AS","15m VERT"}):(j?QStringList{"SAME TX","80m BVG NE","80m BVG SW","80m BVG NW","80m BVG SE"}:QStringList{"80m V NW","80m V NE","80m V SW","80m V SE","80m DIPOLE"});for(int i=0;i<names.size();i++){auto *b=new QPushButton(names[i]);b->setStyleSheet("font-size:13px;");b->setCheckable(true);group->addButton(b,i);g->addWidget(b,j,i+1);b->setChecked(i==(j?0:r));}connect(station,&QComboBox::currentIndexChanged,group,[group,r,j](int){group->button(j?0:r)->setChecked(true);});}
 auto refresh=[=](){routes->setEnabled(!lock->isChecked()&&!ptt->isChecked());status->setText(ptt->isChecked()?"INHIBIT":lock->isChecked()?"LOCKED":"READY");};connect(lock,&QPushButton::toggled,p,refresh);connect(ptt,&QPushButton::toggled,p,refresh);connect(station,&QComboBox::currentIndexChanged,p,[=](int){lock->setChecked(false);ptt->setChecked(false);});
 }
 connect(single,&QPushButton::toggled,this,[this](bool b){panels[1]->setVisible(!b);});
 setStyleSheet("QWidget{background:#0d1722;color:#dce7ef;font-size:12px;} QFrame#panel{background:#10131f;border:1px solid #344b60;border-radius:3px;} QPushButton,QComboBox{background:#1d3043;border:1px solid #365069;border-radius:2px;padding:2px 6px;min-height:14px;font-weight:medium;} QPushButton:checked{background:#087eb7;border-color:#42b4e6;} QPushButton:disabled{color:#536273;} QLabel{background:transparent;} QMenu{background:#182939;color:#dce7ef;} QMenu::item:selected{background:#087eb7;}");
 auto *handle=new QSizeGrip(this);top->addWidget(handle);resize(1050,100);restoreGeometry(settings.value("geometryV03").toByteArray());
 }
 bool eventFilter(QObject *obj,QEvent *event) override {if(!docking && event->type()==QEvent::MouseButtonPress){auto *e=static_cast<QMouseEvent*>(event);if(e->button()==Qt::LeftButton && windowHandle()){windowHandle()->startSystemMove();return true;}}return QWidget::eventFilter(obj,event);}
 void closeEvent(QCloseEvent *e) override{closing=true;settings.setValue("geometryV03",saveGeometry());QWidget::closeEvent(e);QApplication::quit();}
};
int main(int argc,char **argv){QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);Toolbar w;w.show();return app.exec();}
