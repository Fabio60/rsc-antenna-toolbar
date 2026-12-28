#include <QtWidgets>
#include <array>
#include <QtNetwork>
#ifdef Q_OS_MAC
#include <ApplicationServices/ApplicationServices.h>
#endif
// Dock reads public window metadata only and moves our own toolbar.
struct DockWindow {
 QString owner;
 qint64 id;
 QRect rect;
};
static QList<DockWindow> visibleWindows(){
 QList<DockWindow> result;
#ifdef Q_OS_MAC
 auto list=CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,kCGNullWindowID);
 if(!list) return result;
 for(CFIndex i=0;i<CFArrayGetCount(list);++i){
  auto d=(CFDictionaryRef)CFArrayGetValueAtIndex(list,i);
  int layer=-1;
  auto l=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowLayer);
  if(!l || !CFNumberGetValue(l,kCFNumberIntType,&layer) || layer!=0) continue;
  qint64 id=0,pid=0;
  auto number=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowNumber);
  auto process=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowOwnerPID);
  if(!number || !CFNumberGetValue(number,kCFNumberSInt64Type,&id) || id<=0) continue;
  if(!process || !CFNumberGetValue(process,kCFNumberSInt64Type,&pid) || pid==QCoreApplication::applicationPid()) continue;
  CGRect b{};
  auto bounds=(CFDictionaryRef)CFDictionaryGetValue(d,kCGWindowBounds);
  if(!bounds || !CGRectMakeWithDictionaryRepresentation(bounds,&b)) continue;
  QRect q(qRound(b.origin.x),qRound(b.origin.y),qRound(b.size.width),qRound(b.size.height));
  if(q.width()<320 || q.height()<150) continue;
  auto name=(CFStringRef)CFDictionaryGetValue(d,kCGWindowOwnerName);
  result.append(DockWindow{name ? QString::fromCFString(name) : QString("PID %1").arg(pid),id,q});
 }
 CFRelease(list);
#endif
 return result;
}
static QRect dockWindow(const QList<DockWindow> &windows,qint64 selected){
 QRect best;
 for(const auto &w:windows){
  if(selected){
   if(w.id==selected) return w.rect;
   continue;
  }
  auto key=w.owner.toLower();
  key.replace(QChar(0x00e6),QStringLiteral("ae"));
  key.remove(QRegularExpression("[^a-z0-9]"));
  if(!key.startsWith("aethersdr")) continue;
  const auto &q=w.rect;
  if(qint64(q.width())*q.height()>qint64(best.width())*best.height()) best=q;
 }
 return best;
}
static QRect dockPosition(QRect q,QRect area,int minWidth,int h){
 const int w=qMax(minWidth,qMin(q.width(),area.width()));
 const int x=qBound(area.left(),q.x(),qMax(area.left(),area.right()+1-w));
 int y=q.bottom()+2;
 if(y+h>area.bottom()+1) y=q.bottom()-h+1;
 y=qBound(area.top(),y,qMax(area.top(),area.bottom()+1-h));
 return QRect(x,y,w,h);
}
class Toolbar : public QWidget {
 std::array<QWidget*,2> panels{};
 bool docking=false; qint64 dockId=0; bool closing=false;
 QNetworkAccessManager net{this};
 QComboBox *st=nullptr; QLabel *link=nullptr;
 std::array<QWidget*,2> demoRoutes{},liveRoutes{};
 std::array<QGridLayout*,2> grids{};
 std::array<QLabel*,2> freq{},states{};
 std::array<QPushButton*,2> locks{},slices{};
 std::array<QAction*,2> tests{};
 QUrl base; bool live=false,busy=false,armed=false; QJsonObject stationData,profileData;
 static int num(QJsonValue v){return v.toVariant().toInt();}
 static bool flag(QJsonValue v){return v.isBool()?v.toBool():QStringList{"1","true","yes"}.contains(v.toVariant().toString().toLower());}
 static QString str(QJsonObject o,QStringList keys){for(auto k:keys){auto v=o.value(k).toVariant().toString();if(!v.isEmpty())return v;}return {};}
 static int ident(QString s){auto m=QRegularExpression("(\\d+)$").match(s);return m.hasMatch()?m.captured(1).toInt():0;}
 void request(QString path,QByteArray body,std::function<void(QJsonObject,bool)> done){
 QUrl u=base;u.setPath(path);QNetworkRequest req(u);req.setTransferTimeout(4000);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
 QNetworkReply *reply;if(body.isEmpty())reply=net.get(req);else{req.setHeader(QNetworkRequest::ContentTypeHeader,"application/x-www-form-urlencoded");reply=net.post(req,body);}
 connect(reply,&QNetworkReply::finished,this,[reply,done](){auto doc=QJsonDocument::fromJson(reply->readAll());bool ok=reply->error()==QNetworkReply::NoError&&doc.isObject();reply->deleteLater();done(doc.object(),ok);});
 }
 void offline(){link->setText("● LIVE / OFFLINE");for(auto w:liveRoutes)w->setEnabled(false);for(auto l:freq)l->setText("—");for(auto l:states)l->setText("OFFLINE");}
 void poll(){if(!live||busy)return;busy=true;request("/api/stations",{},[this](QJsonObject a,bool ok){if(!ok){busy=false;offline();return;}request("/api/profile-antennas",{},[this,a](QJsonObject b,bool ok){busy=false;if(!ok){offline();return;}stationData=a;profileData=b;renderLive();});});}
 void renderLive(){
 auto arr=stationData.value("routedStations").toArray();if(arr.isEmpty())arr=stationData.value("routed_stations").toArray();
 int old=st->currentData().toInt();QSignalBlocker block(st);st->clear();QJsonObject selected;
 for(auto v:arr){auto o=v.toObject();if(!flag(o.value("online"))&&!flag(o.value("connected"))&&!flag(o.value("available")))continue;int id=ident(str(o,{"station","stationLabel","label","name","id"}));if(id>0){st->addItem(QString("STN %1").arg(id),id);if(id==old)st->setCurrentIndex(st->count()-1);}}
 int sid=st->currentData().toInt();for(auto v:arr){auto o=v.toObject();if(ident(str(o,{"station","stationLabel","label","name","id"}))==sid)selected=o;}
 link->setText(sid>0?(armed?"● LIVE / CONTROL":"● LIVE / MONITOR"):"● LIVE / NO STN");
 for(int r=0;r<2;r++){auto *g=grids[r];while(auto item=g->takeAt(0)){delete item->widget();delete item;}QJsonObject radio,ctx;auto radios=selected.value("radios").toArray();if(radios.isEmpty())radios=selected.value("radio").toArray();for(auto v:radios){auto o=v.toObject();if(ident(str(o,{"radio","radioName","name","id","radioNr"}))==r+1)radio=o;}
 for(auto v:profileData.value("effectiveContexts").toArray()){auto o=v.toObject();if(num(o.value("station"))==sid&&num(o.value("radio"))==r+1){if(!ctx.isEmpty()){ctx={};break;}ctx=o;}}
 int lf=num(ctx.value("lf"));double khz=str(radio,{"rxKHz","rx_khz","rxKhz","freqKHz","frequencyKHz","frequency_khz"}).toDouble();bool tx=flag(radio.value("tx"))||flag(radio.value("isTX"))||flag(radio.value("isTx"))||flag(radio.value("transmitting"))||flag(ctx.value("tx"));bool valid=sid>0&&!radio.isEmpty()&&lf>0&&khz>0;
 freq[r]->setText(valid?QString("R%1 · %2 kHz %3").arg(r+1).arg(khz,0,'f',3).arg(str(radio,{"mode","radioMode"})):QString("R%1 · —").arg(r+1));states[r]->setText(tx?"TX":valid?"LIVE":"NO DATA");liveRoutes[r]->setEnabled(valid&&!tx);int rx=-1,txid=-1;for(auto v:profileData.value("slots").toArray()){auto o=v.toObject();if(num(o.value("station"))==sid&&num(o.value("radio"))==r+1&&num(o.value("lf"))==lf){if(flag(o.value("rxFound")))rx=num(o.value("rxId"));if(flag(o.value("txFound")))txid=num(o.value("txId"));}}
 for(int j=0;j<2;j++){auto *label=new QLabel(j?"RX":"TX");label->setStyleSheet(j?"color:#639fea":"color:#f36a66");g->addWidget(label,j,0);int col=1;for(auto v:ctx.value("antennas").toArray()){auto o=v.toObject();if(flag(o.value(j?"txOnly":"rxOnly"))||flag(o.value(j?"TXOnly":"RXOnly")))continue;if(!o.contains("id"))continue;int id=num(o.value("id"));QString name=str(o,{"shortName","ShortName","longName","LongName","name"});if(name.isEmpty())name=QString("ID %1").arg(id);auto *b=new QPushButton(name);b->setCheckable(true);int authoritative=j?rx:txid;b->setChecked(authoritative>=0?authoritative==id:flag(o.value(j?"rxSelected":"txSelected")));b->setEnabled(armed&&valid&&!tx&&flag(o.value("available")));b->setToolTip(str(o,{"reason","availabilityReason"}));g->addWidget(b,j,col++);connect(b,&QPushButton::clicked,this,[this,sid,r,lf,id,j,b](){b->setChecked(!b->isChecked());if(!armed||busy||!live||st->currentData().toInt()!=sid)return;busy=true;for(auto w:liveRoutes)w->setEnabled(false);QUrlQuery q;q.addQueryItem("station",QString::number(sid));q.addQueryItem("radio",QString::number(r+1));q.addQueryItem("lf",QString::number(lf));q.addQueryItem("id",QString::number(id));q.addQueryItem("mode",j?"RX":"TX");request("/api/profile-antennas/select-effective",q.toString(QUrl::FullyEncoded).toUtf8(),[this](QJsonObject o,bool ok){busy=false;if(!ok||!flag(o.value("ok"))){link->setToolTip(str(o,{"error","reason"}));}poll();});});}}
 }
 }
 QSettings settings{"RSC","AntennaToolbar"};
public:
 Toolbar(){
 setWindowTitle("RSC Antenna Toolbar v0.4.1 — DEMO"); setWindowFlags(Qt::Window | Qt::FramelessWindowHint); setMinimumWidth(800);
 auto *root=new QVBoxLayout(this); root->setContentsMargins(5,3,5,3); root->setSpacing(3);
 auto *top=new QHBoxLayout; root->addLayout(top); auto *grip=new QLabel("RSC  Antenna Control  ·  v0.4.1"); grip->setStyleSheet("color:#58bfdc;font-weight:bold;"); grip->setCursor(Qt::SizeAllCursor); grip->installEventFilter(this); top->addWidget(grip);
 auto *station=new QComboBox; station->addItems({"STN 1","STN 2","STN 3"}); top->addWidget(station);st=station; top->addStretch();
 auto *demo=new QLabel("● DEMO / OFFLINE"); demo->setStyleSheet("color:#d5b66d"); top->addWidget(demo);link=demo;
 auto *pin=new QPushButton("Pin"); pin->setCheckable(true); top->addWidget(pin);
 connect(pin,&QPushButton::toggled,this,[this](bool b){setWindowFlag(Qt::WindowStaysOnTopHint,b);show();});
 auto *single=new QPushButton("1 Radio"); single->setCheckable(true); top->addWidget(single); auto *dock=new QPushButton("Dock");
 dock->setCheckable(true);
 top->addWidget(dock);
 auto *timer=new QTimer(this);
 timer->setInterval(350);
 auto track=[this,dock](){
  if(!docking || closing) return;
  auto q=dockWindow(visibleWindows(),dockId);
  if(q.isEmpty()){
   dock->setText("Dock …");
   dock->setToolTip("Waiting for a visible window on this desktop. Use the gear menu to choose a window.");
   return;
  }
  dock->setText("Dock ✓");
  auto *scr=QGuiApplication::screenAt(q.center());
  if(!scr) scr=screen();
  if(!scr) return;
  auto target=dockPosition(q,scr->availableGeometry(),qMax(minimumWidth(),minimumSizeHint().width()),height());
  dock->setToolTip(target.intersects(q) ? "No room below: shorten the SDR window or use Pin." : "Following window. Click to detach.");
  if(geometry()!=target) setGeometry(target);
 };
 connect(timer,&QTimer::timeout,this,track);
 connect(dock,&QPushButton::toggled,this,[this,dock,timer,track](bool enabled){
  docking=enabled;
  if(enabled){
   track();
   timer->start();
  }else{
   timer->stop();
   dockId=0;
   dock->setText("Dock");
   dock->setToolTip("Follow AetherSDR");
  }
 });
#ifndef Q_OS_MAC
 dock->setEnabled(false);
 dock->setToolTip("Auto Dock requires macOS");
#endif
 auto *menu=new QPushButton("⚙"); top->addWidget(menu); auto *m=new QMenu(menu);
#ifdef Q_OS_MAC
 m->addAction("Dock to window…",this,[this,dock,track](){
  const auto windows=visibleWindows();
  if(windows.isEmpty()){
   QMessageBox::information(this,"Auto Dock","No regular windows found. Open AetherSDR on this desktop, outside full screen.");
   return;
  }
  QStringList labels;
  for(const auto &w:windows){
   labels.append(QString("%1  ·  %2 × %3  ·  #%4").arg(w.owner).arg(w.rect.width()).arg(w.rect.height()).arg(w.id));
  }
  bool ok=false;
  auto choice=QInputDialog::getItem(this,"Auto Dock","Select the main AetherSDR window:",labels,0,false,&ok);
  auto i=labels.indexOf(choice);
  if(!ok || i<0) return;
  dockId=windows.at(i).id;
  if(docking) track(); else dock->setChecked(true);
 });
#endif
  m->addAction("Fit screen width",this,[this,dock](){dock->setChecked(false);auto a=screen()->availableGeometry();setGeometry(a.x(),a.bottom()-height()+1,a.width(),height());}); m->addAction("Restore compact width",this,[this,dock](){dock->setChecked(false);resize(1050,height());}); menu->setMenu(m); auto *close=new QPushButton("×");top->addWidget(close);connect(close,&QPushButton::clicked,this,&QWidget::close);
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
 select(r?1:0);head->addWidget(slice);slices[r]=slice;
 freq[r]=new QLabel(r?"R2  ·  21.200.000  USB":"R1  ·  3.833.400  USB");head->addWidget(freq[r]);head->addStretch();
 auto *lock=new QPushButton("LOCK");lock->setToolTip("Manual lock (demo)");lock->setCheckable(true);head->addWidget(lock);locks[r]=lock;auto *ptt=new QPushButton("PTT TEST");ptt->setCheckable(true);ptt->hide(); auto *test=m->addAction(r?"Simulate PTT R2":"Simulate PTT R1");test->setCheckable(true);tests[r]=test;connect(test,&QAction::toggled,ptt,&QPushButton::setChecked);connect(ptt,&QPushButton::toggled,test,&QAction::setChecked);
 auto *status=new QLabel("READY");head->addWidget(status);states[r]=status;
 auto *routes=new QWidget;demoRoutes[r]=routes;v->addWidget(routes);liveRoutes[r]=new QWidget;grids[r]=new QGridLayout(liveRoutes[r]);grids[r]->setContentsMargins(0,0,0,0);grids[r]->setSpacing(2);v->addWidget(liveRoutes[r]);liveRoutes[r]->hide();auto *g=new QGridLayout(routes);g->setContentsMargins(0,0,0,0);g->setSpacing(2);
 for(int j=0;j<2;j++){auto *label=new QLabel(j?"RX":"TX");label->setStyleSheet(j?"color:#639fea;font-weight:bold;":"color:#f36a66;font-weight:bold;");g->addWidget(label,j,0);auto *group=new QButtonGroup(routes);group->setExclusive(true);QStringList names=r?(j?QStringList{"SAME TX","15m EU","15m NA","15m SA","15m AS"}:QStringList{"15m EU","15m NA","15m SA","15m AS","15m VERT"}):(j?QStringList{"SAME TX","80m BVG NE","80m BVG SW","80m BVG NW","80m BVG SE"}:QStringList{"80m V NW","80m V NE","80m V SW","80m V SE","80m DIPOLE"});for(int i=0;i<names.size();i++){auto *b=new QPushButton(names[i]);b->setStyleSheet("font-size:13px;");b->setCheckable(true);group->addButton(b,i);g->addWidget(b,j,i+1);b->setChecked(i==(j?0:r));}connect(station,&QComboBox::currentIndexChanged,group,[group,r,j](int){group->button(j?0:r)->setChecked(true);});}
 auto refresh=[=](){routes->setEnabled(!lock->isChecked()&&!ptt->isChecked());status->setText(ptt->isChecked()?"INHIBIT":lock->isChecked()?"LOCKED":"READY");};connect(lock,&QPushButton::toggled,p,refresh);connect(ptt,&QPushButton::toggled,p,refresh);connect(station,&QComboBox::currentIndexChanged,p,[=](int){lock->setChecked(false);ptt->setChecked(false);});
 }
 auto *control=m->addAction("Enable LIVE antenna control");control->setCheckable(true);control->setEnabled(false);
 connect(control,&QAction::toggled,this,[this](bool b){armed=b;for(auto w:liveRoutes)w->setEnabled(false);poll();});
 m->addAction("Connect RSC Server",this,[this,control](){if(busy)return;bool ok=false;auto host=QInputDialog::getText(this,"RSC Server","Server IP or hostname:",QLineEdit::Normal,settings.value("server","192.168.1.100").toString(),&ok).trimmed();if(!ok||host.isEmpty())return;QUrl u("http://"+host);if(!u.isValid()||u.host().isEmpty()||!u.userInfo().isEmpty()||!u.path().isEmpty())return;base=u;settings.setValue("server",host);live=true;armed=false;control->setChecked(false);control->setEnabled(true);for(int r=0;r<2;r++){demoRoutes[r]->hide();liveRoutes[r]->show();locks[r]->hide();slices[r]->hide();tests[r]->setEnabled(false);}offline();poll();});
 auto *pollTimer=new QTimer(this);pollTimer->setInterval(2000);connect(pollTimer,&QTimer::timeout,this,[this](){poll();});pollTimer->start();
 connect(st,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){if(live){for(auto w:liveRoutes)w->setEnabled(false);poll();}});
 connect(single,&QPushButton::toggled,this,[this](bool b){panels[1]->setVisible(!b);});
 setStyleSheet("QWidget{background:#0d1722;color:#dce7ef;font-size:12px;} QFrame#panel{background:#10131f;border:1px solid #344b60;border-radius:3px;} QPushButton,QComboBox{background:#1d3043;border:1px solid #365069;border-radius:2px;padding:2px 6px;min-height:14px;font-weight:medium;} QPushButton:checked{background:#087eb7;border-color:#42b4e6;} QPushButton:disabled{color:#536273;} QLabel{background:transparent;} QMenu{background:#182939;color:#dce7ef;} QMenu::item:selected{background:#087eb7;}");
 auto *handle=new QSizeGrip(this);top->addWidget(handle);resize(1050,100);restoreGeometry(settings.value("geometryV03").toByteArray());
 }
 bool eventFilter(QObject *obj,QEvent *event) override {if(!docking && event->type()==QEvent::MouseButtonPress){auto *e=static_cast<QMouseEvent*>(event);if(e->button()==Qt::LeftButton && windowHandle()){windowHandle()->startSystemMove();return true;}}return QWidget::eventFilter(obj,event);}
 void closeEvent(QCloseEvent *e) override{closing=true;settings.setValue("geometryV03",saveGeometry());QWidget::closeEvent(e);QApplication::quit();}
};
int main(int argc,char **argv){QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);Toolbar w;w.show();return app.exec();}
