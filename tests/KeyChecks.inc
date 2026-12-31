// Called inside checkPanels(), using a disposable INI file and no RSC connection.
 {
  auto require=[](bool ok,const char *label){if(!ok)throw std::runtime_error(label);};
  const RouteSlot pos{0,1,0}, other{1,1,0}, txpos{0,0,0};
  QKeyEvent bare(QEvent::KeyPress,Qt::Key_A,Qt::NoModifier,0,65,0);
  require(!RouteChord::capture(bare).valid(),"plain letter");
  QKeyEvent f(QEvent::KeyPress,Qt::Key_F9,Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier,
              0,0x65,0);
  const auto chord=RouteChord::capture(f);
  require(chord.valid(),"F9 capture");
  QKeyEvent num(QEvent::KeyPress,Qt::Key_1,Qt::KeypadModifier,0,0x53,0);
  auto single=RouteChord::capture(num);
  require(single.valid(),"keypad capture");
  AntennaKeyMap map;map.insert(pos,chord);map.insert(txpos,single);
  require(duplicateKey(map,pos,chord).isEmpty() && duplicateKey(map,other,chord)==pos.label(),"duplicate");
  QSettings file("roundtrip.ini",QSettings::IniFormat);
  saveRouteKeys(file,map);
  const auto copy=loadRouteKeys(file);
  require(copy.size()==2 && copy.value(pos).sameKey(chord) && copy.value(txpos).sameKey(single),"key settings");
  saveRouteKeys(file,{});
  require(loadRouteKeys(file).isEmpty(),"clear assignments");

  // Reserve one unusual chord briefly on the CI desktop. No keystroke is
  // generated and this callback has no access to the toolbar or the radio.
  {
   NativeRouteKeys native([](RouteSlot){});
   auto trial=chord;
#ifdef Q_OS_WIN
   trial.vk=0x78; // VK_F9
#else
   trial.vk=0x65; // kVK_F9
#endif
   AntennaKeyMap probe;probe.insert(pos,trial);
   const QString result=native.bind(probe);
   native.clear();
   if(result.isEmpty()){
    require(native.bind(probe).isEmpty(),"register again after release");
    native.clear();
    std::cout<<"NATIVE KEYS PASS: register, release, re-register"<<std::endl;
   }else std::cout<<"NATIVE KEYS NOT TESTED: no registration on this runner"<<std::endl;
  }

  Toolbar k;
  k.show();
  QApplication::processEvents();
  require(!k.keysToggle->isChecked(),"disarmed on launch");
  k.routeKeys=copy;
  int presses=0;
  auto *demo=k.demoButtons[0][1].front();
  QObject::connect(demo,&QPushButton::clicked,&k,[&presses](){++presses;});
  k.useRouteKey(pos);
  require(presses==0,"not enabled");
  // Exercise dispatch, without registering any key during the UI tests.
  QSignalBlocker block(k.keysToggle);
  k.keysToggle->setChecked(true);
  k.useRouteKey(pos);
  require(presses==1,"one DEMO click");
  k.tests[0]->setChecked(true);k.useRouteKey(pos);k.tests[0]->setChecked(false);
  k.locks[0]->setChecked(true);k.useRouteKey(pos);k.locks[0]->setChecked(false);
  require(presses==1,"PTT / LOCK demo guard");
  k.panels[1]->hide();
  require(!k.currentKeyTarget(other),"hidden R2");
  k.panels[1]->show();
  for(int r:{0,1})for(int j:{0,1})for(int i=0;i<k.demoButtons[r][j].size();++i)
   require(k.currentKeyTarget({r,j,i})==k.demoButtons[r][j].at(i),"four demo rows");
  k.editingKeys=true;require(!k.currentKeyTarget(pos),"editor");k.editingKeys=false;

  k.st->setCurrentIndex(k.st->findData(1));
  require(k.st->currentData().toInt()==1,"fixture station");
  k.live=true;k.armed=true;
  k.demoRoutes[0]->hide();k.liveRoutes[0]->show();
  auto grid=[&](int lf,int id,bool available){
   k.radiosNow[0]=QJsonObject{{"valid",true},{"rxKHz",lf+50},{"tx",false}};
   QJsonArray rows{QJsonObject{{"id",51},{"txOnly",true},{"available",true}},
                   QJsonObject{{"id",id},{"rxOnly",true},{"available",available}}};
   QJsonObject ctx{{"station",1},{"radio",1},{"lf",lf},{"antennas",rows}};
   require(k.renderRoutes(1,0,lf,ctx,QJsonObject{}),"test grid");
   // Qt posts Show events for widgets inserted in a visible layout.
   // Return to the GUI loop just as a real profile response does before
   // testing the live position, without skipping the visibility guard.
   QApplication::processEvents();
   require(k.shown[0].control && k.liveRoutes[0]->isEnabled(),"live authority");
   require(k.buttons[0][0].size()==1 && k.buttons[0][1].size()==1,"one per role");
   require(k.buttons[0][1].front()->isVisibleTo(&k),"live grid mapped");
  };
  grid(1800,42,true);
  require(k.currentKeyTarget(pos) && k.currentKeyTarget(pos)->antennaId==42 &&
          k.currentKeyTarget(txpos) && k.currentKeyTarget(txpos)->antennaId==51,"separate RX and TX");
  k.radiosNow[0]["rxKHz"]=3550;
  require(!k.currentKeyTarget(pos),"changing band");
  grid(3500,63,true);
  require(k.currentKeyTarget(pos) && k.currentKeyTarget(pos)->antennaId==63,"follow button after rebuild");
  require(!k.currentKeyTarget({0,1,1})&&!k.currentKeyTarget({-1,1,0}),"missing position");
  // Remove only the network slot before using this test live-style button.
  auto *rx=k.buttons[0][1].front();
  QObject::disconnect(rx,nullptr,&k,nullptr);
  int selected=-1;
  QObject::connect(rx,&QPushButton::clicked,&k,[&selected,rx](){selected=rx->antennaId;});
  k.useRouteKey(pos);
  require(selected==63,"one RX dispatch on second band");
  k.busy=true;require(!k.currentKeyTarget(pos),"HTTP busy");k.busy=false;
  k.pendingRadio=1;require(!k.currentKeyTarget(pos),"pending R2");k.pendingRadio=-1;
  k.armed=false;require(!k.currentKeyTarget(pos),"monitor");k.armed=true;
  k.radiosNow[0]["tx"]=true;require(!k.currentKeyTarget(pos),"PTT");k.radiosNow[0]["tx"]=false;
  k.shown[0].sid=3;require(!k.currentKeyTarget(pos),"other station");k.shown[0].sid=1;
  k.confirmedAt[0]=k.clockLive.elapsed()-3000;require(!k.currentKeyTarget(pos),"expired");
  grid(3500,63,false);require(!k.currentKeyTarget(pos),"shared antenna in use");
  grid(3500,63,true);k.hold(0,"STALE");require(!k.currentKeyTarget(pos),"profile error");
  k.keysToggle->setChecked(false);
  k.live=false;k.hide();
  std::cout<<"KEYS PASS: position across bands, four rows, save/clear, conflicts, demo click, offline guards"<<std::endl;
 }
