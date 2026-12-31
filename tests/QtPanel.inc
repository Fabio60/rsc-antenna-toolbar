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
    if(!txButton->toolTip().isEmpty()||!rxButton->toolTip().isEmpty()||txButton->isEnabled()||rxButton->isEnabled() ||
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
