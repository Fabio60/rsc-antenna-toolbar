// Compiled ONLY in RSCPanelCheck; the normal product has its original main().
// Uses real Qt buttons with handcrafted controller data. No live session.
#include <stdexcept>
#include <iostream>
int checkPanels(){
 Toolbar w;
 if(w.live)throw std::runtime_error("Expected offline window");
 if(!w.keysToggle||w.keysToggle->isChecked()||w.keysStation!=1||w.st->currentData().toInt()!=1)
  throw std::runtime_error("Unexpected shortcut state at startup");
 std::cout << "BOOT PASS: STN 1, Keys off, offline" << std::endl;
 const QRect area(0,0,1920,1080), target(25,30,1100,620), alternateRect(20,30,900,450);
 const QList<DockWindow> samples{{"AetherSDR",301,target},{"ÆtherSDR",302,alternateRect},{"Other",303,area}};
 if(dockWindow(samples,0)!=target || dockWindow(samples,302)!=alternateRect ||
    !dockWindow(samples,999).isEmpty() || dockPosition(target,area,800,102)!=QRect(25,651,1100,102))
   throw std::runtime_error("dock geometry or target");
 w.resize(1120,128);
 w.show();
 QApplication::processEvents();
 if(!w.grab().save(QCoreApplication::applicationDirPath()+"/Toolbar-demo.png"))throw std::runtime_error("preview");
 w.hide();
 int cycles=0;
 for(int local:{3,1}){
  const int remote=4-local;
  for(int r:{0,1}){
   const int lf=r?3500:1800;
   w.radiosNow[r]=QJsonObject{{"valid",true},{"rxKHz",lf+50},{"tx",false}};
   auto render=[&](bool free,bool control,bool tx,int revision){
    w.armed=control;
    QJsonObject a{{"id",42},{"shortName","TEST"},{"available",free},
      {"rxOnly",false},{"txOnly",false},{"rxSelected",false},{"txSelected",false},
      {"ownerStation",free?0:remote},{"ownerRadio",free?0:1},
      {"reason",free?"AVAILABLE":"INUSE_CONFLICT"}};
    QJsonObject ctx{{"station",local},{"radio",r+1},{"lf",lf},{"tx",tx},{"antennas",QJsonArray{a}}};
    QJsonObject catalogue{{"profileLoaded",true},{"slotRevision",revision}};
    if(!w.renderRoutes(local,r,lf,ctx,catalogue))throw std::runtime_error("panel rejected");
   };
   render(false,true,false,120);
   for(int j:{0,1}){
    if(w.buttons[r][j].size()!=1 || w.buttons[r][j].front()->isEnabled())
     throw std::runtime_error("busy should be disabled");
   }
   auto txButton=w.buttons[r][0].front(),rxButton=w.buttons[r][1].front();
   for(int i=0;i<8;i++){
    const int rev=121+i;
    render(false,true,false,rev);
    if(!txButton->toolTip().contains(QString("STN%1 R1").arg(remote))||rxButton->toolTip().isEmpty()||txButton->isEnabled()||rxButton->isEnabled() ||
       !txButton->accessibleDescription().contains(QString("S%1/R1").arg(remote)))throw std::runtime_error("occupied");
    render(true,true,false,rev);
    if(w.buttons[r][0].front()!=txButton || w.buttons[r][1].front()!=rxButton ||
       !txButton->isEnabled()||!rxButton->isEnabled() ||
       txButton->accessibleDescription().contains(QString("S%1/R1").arg(remote)))throw std::runtime_error("release");
    ++cycles;
   }
   render(true,false,false,142);
   if(txButton->isEnabled()||rxButton->isEnabled())throw std::runtime_error("monitor");
   render(true,true,true,143);
   if(txButton->isEnabled()||rxButton->isEnabled())throw std::runtime_error("PTT");
  }
 }
 // Replay the 20 m cases: selected != usable; slotRevision is not a lock revision.
 {
  auto expect=[](bool ok,const char *label){if(!ok)throw std::runtime_error(label);};
  Toolbar a(1),b(3);
  auto shared=[](int owner,int radio,int id,const QString &label){
   return QJsonObject{{"id",id},{"shortName",label},{"available",owner==0},
     {"reason",owner?"INUSE_CONFLICT":"AVAILABLE"},{"ownerStation",owner},{"ownerRadio",radio}};
  };
  auto frame=[](int khz){
   Toolbar::StationFrame f;
   QJsonObject radio{{"id",1},{"valid",true},{"rxKHz",khz},{"rxAntenna","20m USA"}};
   if(khz)f.online.insert(2,QJsonObject{{"station",2},{"online",true},{"radios",QJsonArray{radio}}});
   return f;
  };
  auto show20=[&](Toolbar &bar,int sid,int r,int usaOwner,int saOwner,bool control,bool ptt=false){
   bar.armed=control;
   bar.radiosNow[r]=QJsonObject{{"valid",true},{"rxKHz",sid==1?14000:14100},{"tx",ptt}};
   const int rx=sid==1?8:7;
   QJsonArray rows{shared(usaOwner,1,6,"20m USA"),shared(sid==1?3:0,2,7,"20m EU"),
                   shared(saOwner,saOwner==3?2:1,8,"20m SA")};
   QJsonObject ctx{{"station",sid},{"radio",r+1},{"lf",14000},{"tx",ptt},{"antennas",rows}};
   QJsonObject slot{{"station",sid},{"radio",r+1},{"lf",14000},{"rxFound",true},{"rxId",rx},
                    {"txFound",true},{"txId",8}};
   QJsonObject p{{"slotRevision",27058},{"slots",QJsonArray{slot}}};
   expect(bar.renderRoutes(sid,r,14000,ctx,p),"20m route context");
  };
  show20(a,1,0,2,3,false);
  show20(b,3,1,2,1,false);
  auto *sa=a.buttons[0][0].at(2);
  expect(sa->inConflict() && a.buttons[0][1].at(2)->inConflict() &&
     a.states[0]->text()=="RX/TX CONFLICT" && sa->toolTip().contains("STN3 R2"),"S1 TX+RX SA");
  expect(b.states[1]->text()=="TX CONFLICT" && b.buttons[1][0].at(2)->inConflict() &&
     !b.buttons[1][1].at(2)->inConflict() && b.buttons[1][1].at(1)->routeFree() &&
     b.buttons[1][1].at(1)->isChecked(),"S3 TX SA and independent RX EU");
  expect(!a.buttons[0][0].first()->inConflict()&&!a.buttons[0][0].first()->routeFree(),
         "occupied non-selected is not an alarm");
  // Exercise the common unchanged-reply path, including stale data recovery.
  a.hold(0,"STALE");
  expect(!sa->inConflict() && !sa->isEnabled() && sa->toolTip().isEmpty(),"stale is not live");
  show20(a,1,0,2,3,false);
  expect(sa->inConflict() && a.states[0]->text()=="RX/TX CONFLICT","same revision after error");
  for(int sid:{1,3}){
   auto &bar=sid==1?a:b;
   const int r=sid==1?0:1;
   auto *usa=bar.buttons[r][0].first();
   expect(bar.peersChanged(frame(14200),sid,r,14000),"STN2 entered 20m");
   expect(!bar.peersChanged(frame(14212),sid,r,14000),"same band tuning");
   expect(bar.peersChanged(frame(28200),sid,r,14000),"STN2 left 20m");
   expect(!bar.peersChanged(frame(28200),sid,r,14000),"no repeated request");
   expect(!usa->routeFree() && !usa->isEnabled(),"do not infer release");
   show20(bar,sid,r,2,0,false);
   expect(!usa->routeFree() && !usa->isEnabled(),"controller still busy");
   show20(bar,sid,r,0,0,false);
   expect(usa->routeFree()&&!usa->isEnabled()&&usa->toolTip().isEmpty(),"free shown in monitor");
   expect(!bar.buttons[r][0].at(2)->inConflict() && bar.buttons[r][0].at(2)->isChecked() &&
      bar.states[r]->text()=="LIVE","SA restored without changing slot");
   show20(bar,sid,r,0,0,true);
   expect(usa==bar.buttons[r][0].first()&&usa->isEnabled(),"reuse and enable after explicit release");
   show20(bar,sid,r,0,0,true,true);
   expect(!usa->isEnabled()&&bar.states[r]->text()=="TX","PTT never enables");
   expect(bar.peersChanged(frame(14200),sid,r,14000) && bar.peersChanged(frame(0),sid,r,14000),
          "owner offline");
  }
  std::cout<<"CONFLICT PASS: 20m SA TX, RX/TX, owner, stale, STN2 leave, same revision, monitor/control/PTT"<<std::endl;
 }
 #include "KeyChecks.inc"
 std::cout<<"QT PANEL PASS "<<cycles<<" 160/80 RX+TX, STN 1 <-> STN 3, monitor and TX lock."<<std::endl;
 return 0;
}
int main(int argc,char **argv){
 QApplication app(argc,argv);
 QStandardPaths::setTestModeEnabled(true);
 QTemporaryDir tmp;
 if(!tmp.isValid())return 2;
 QDir::setCurrent(tmp.path());
 QSettings::setDefaultFormat(QSettings::IniFormat);
 QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
 try{return checkPanels();}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
