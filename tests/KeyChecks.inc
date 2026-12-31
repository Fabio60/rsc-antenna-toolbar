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
  saveRouteKeys(file,1,map);
  const auto copy=loadRouteKeys(file,1);
  require(copy.size()==2 && copy.value(pos).sameKey(chord) && copy.value(txpos).sameKey(single),"key settings");
  // Recreate the interesting parts of the reported /api/stations response.
  // Local and routed R1/R2 deliberately share bands and frequencies.
  const QByteArray raw=R"FIXTURE({
    "localStation":{"station":1,"identity":"STN1","online":true,"radios":[
      {"id":1,"valid":true,"rxKHz":21250,"txKHz":21250,"rxAntenna":"15m USA"},
      {"id":2,"valid":true,"rxKHz":7167,"txKHz":7167,"rxAntenna":"40m Yagi 3el"}]},
    "routedStations":[{"station":3,"online":true,"radios":[
      {"id":1,"valid":true,"rxKHz":21250,"tx":false,"rxAntenna":"15m SA"},
      {"id":2,"valid":true,"rxKHz":7167,"tx":false,"rxAntenna":"40m Dipolo"}]},
     {"station":2,"online":true,"radios":[{"id":1,"valid":true,"rxKHz":14199},
                                         {"id":2,"valid":false,"rxKHz":0}]}]
  })FIXTURE";
  const auto json=QJsonDocument::fromJson(raw).object();
  const auto frame=Toolbar::stationFrame(json);
  const auto a1=Toolbar::stationRadios(frame,1),a3=Toolbar::stationRadios(frame,3);
  auto check=[](bool pass,const char *label){if(!pass)throw std::runtime_error(label);};
  check(frame.online.size()==3 && frame.problem(1).isEmpty(),"local + two routed stations");
  check(Toolbar::rxKHz(a1[0])==21250 && Toolbar::rxKHz(a1[1])==7167,"local frequencies");
  check(Toolbar::radioBand(a1[0])==21000 && Toolbar::radioBand(a1[1])==7000,"local band keys");
  check(a1[0].value("rxAntenna").toString()=="15m USA" && a1[1].value("rxAntenna").toString()=="40m Yagi 3el" &&
        a3[0].value("rxAntenna").toString()=="15m SA" && a3[1].value("rxAntenna").toString()=="40m Dipolo","same frequency, separate antennas");
  check(Toolbar::radioBand(Toolbar::stationRadios(frame,2)[1])==0,"R2 unavailable");
  auto local=json.value("localStation").toObject();
  auto duplicateRadio=local;
  auto channels=local.value("radios").toArray();
  channels.append(channels.at(0).toObject());
  duplicateRadio.insert("radios",channels);
  const auto repeated=Toolbar::stationFrame(QJsonObject{{"localStation",duplicateRadio}});
  std::array<int,2> tallies{};
  auto both=Toolbar::stationRadios(repeated,1,&tallies);
  check(tallies[0]==2 && both[0].isEmpty() && tallies[1]==1 && !both[1].isEmpty(),"duplicate radio isolated");
  const auto localOnly=Toolbar::stationFrame(QJsonObject{{"localStation",local}});
  check(localOnly.online.size()==1 && localOnly.problem(1).isEmpty(),"local-only station");
  auto remote=json;remote.remove("localStation");
  const auto routes=Toolbar::stationFrame(remote);
  check(!routes.problem(1).isEmpty() && routes.problem(3).isEmpty(),"routes only, no fallback");
  local.insert("online",false);
  auto mixed=remote;mixed.insert("localStation",local);
  check(Toolbar::stationFrame(mixed).problem(1)=="STN OFFLINE","local disconnect");
  local.insert("online",true);
  local.insert("station",3);
  mixed.insert("localStation",local);
  const auto conflict=Toolbar::stationFrame(mixed);
  check(conflict.problem(3)=="STN CONFLICT" && Toolbar::stationRadios(conflict,3)[0].isEmpty(),"duplicate id");
  auto compat=Toolbar::stationFrame(QJsonObject{{"local_station",local},{"routed_stations",remote.value("routedStations")}});
  check(compat.problem(3)=="STN CONFLICT" && compat.problem(2).isEmpty(),"legacy spellings");
  std::cout<<"STATION PASS: local 1, routed 3/2, R1 21250 R2 7167, same bands, conflict/offline"<<std::endl;
  // Simulate 0.4.9 storage. Even an intentionally empty STN 3 stays empty.
  file.setValue("routeKeys/v1",file.value(stationKeysPath(1)));
  file.remove(stationKeysPath(1));
  file.sync();
  check(loadRouteKeys(file,1).isEmpty() && loadRouteKeys(file,2).isEmpty() &&
        loadRouteKeys(file,3).value(pos).sameKey(chord),"legacy profile reserved for STN3");
  saveRouteKeys(file,3,{});
  check(loadRouteKeys(file,3).isEmpty() && file.contains("routeKeys/v1"),"do not resurrect a cleared map");
  // Two real Toolbar widgets with distinct QSettings objects on one test file.
  Toolbar firstStation(1), thirdStation(3);
  AntennaKeyMap one,three;
  one.insert(pos,single);three.insert(pos,chord);
  saveRouteKeys(firstStation.settings,1,one);
  saveRouteKeys(thirdStation.settings,3,three);
  firstStation.loadStationKeys();thirdStation.loadStationKeys();
  check(firstStation.routeKeys.value(pos).sameKey(single) &&
        thirdStation.routeKeys.value(pos).sameKey(chord),"same slot, independent keys");
  // Keep the OS out of this phase: deliver a position to each DEMO callback.
  firstStation.show();thirdStation.show();
  QApplication::processEvents();
  int localHits=0,remoteHits=0;
  auto *localButton=firstStation.demoButtons[0][1].front();
  auto *remoteButton=thirdStation.demoButtons[0][1].front();
  QObject::connect(localButton,&QPushButton::clicked,&firstStation,[&localHits](){++localHits;});
  QObject::connect(remoteButton,&QPushButton::clicked,&thirdStation,[&remoteHits](){++remoteHits;});
  {
   QSignalBlocker firstKeys(firstStation.keysToggle);
   QSignalBlocker thirdKeys(thirdStation.keysToggle);
   firstStation.keysToggle->setChecked(true);thirdStation.keysToggle->setChecked(true);
   firstStation.useRouteKey(pos);
   check(localHits==1&&remoteHits==0,"STN 1 alone receives its shortcut");
   thirdStation.useRouteKey(pos);
   check(localHits==1&&remoteHits==1,"STN 3 alone receives its shortcut");
   firstStation.keysToggle->setChecked(false);thirdStation.keysToggle->setChecked(false);
  }
  firstStation.hide();thirdStation.hide();
  firstStation.updateStationChoices(routes);
  check(firstStation.keysStation==1 && firstStation.st->currentData().toInt()==1,"station not redirected");
  firstStation.updateStationChoices(frame);
  check(firstStation.st->currentData().toInt()==1 && thirdStation.st->currentData().toInt()==3,"two station windows");
  {
   QSignalBlocker noGlobalKeys(firstStation.keysToggle);
   firstStation.keysToggle->setChecked(true);
   firstStation.st->setCurrentIndex(firstStation.st->findData(3));
   check(!firstStation.keysToggle->isChecked() && firstStation.keysStation==3 &&
         firstStation.routeKeys.value(pos).sameKey(chord),"switch releases Keys and reloads profile");
  }
  saveRouteKeys(thirdStation.settings,3,{});
  firstStation.st->setCurrentIndex(firstStation.st->findData(1));
  check(firstStation.routeKeys.value(pos).sameKey(single),"other process cleared only STN 3");
  firstStation.st->setCurrentIndex(firstStation.st->findData(3));
  check(firstStation.routeKeys.isEmpty(),"sync after other process clear");
  firstStation.st->setCurrentIndex(firstStation.st->findData(2));
  check(firstStation.routeKeys.isEmpty() && !firstStation.keysToggle->isChecked(),"blank STN 2");
  std::cout<<"PROFILES PASS: two toolbars, same RX slot, separate profiles, migration, clear, switch disarms"<<std::endl;
  saveRouteKeys(file,1,{});
  require(loadRouteKeys(file,1).isEmpty(),"clear assignments");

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
   if(result.isEmpty()){
    NativeRouteKeys second([](RouteSlot){});
    check(!second.bind(probe).isEmpty(),"same global key must not reach two toolbars");
    second.clear();
    std::cout<<"LEASE PASS: second registration refused"<<std::endl;
   }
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
