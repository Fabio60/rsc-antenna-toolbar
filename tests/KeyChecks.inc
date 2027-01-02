// Called inside checkPanels(), using a disposable INI file and no RSC connection.
 {
  auto require=[](bool ok,const char *label){if(!ok)throw std::runtime_error(label);};
  const RouteSlot pos{0,1,0}, other{1,1,0}, txpos{0,0,0};
  // Synthetic events are sent only to a local Qt widget, never to the OS.
  {
#ifdef Q_OS_MAC
   const int one=0x12, vkB=0x0b, vkF=0x65,ctrlKey=Qt::Key_Meta;
#else
   const int one=0x31,vkB=0x42,vkF=0x78,ctrlKey=Qt::Key_Control;
#endif
   const auto ctrl=RouteChord::physicalCtrl();
   const auto shift=Qt::ShiftModifier;
   const auto both=ctrl|shift;
   auto record=[&](int key,Qt::KeyboardModifiers m,int vk){
    QKeyEvent e(QEvent::KeyPress,key,m,0,quint32(vk),0);
    return RouteChord::capture(e);
   };
   auto send=[](QDialog &d,int key,Qt::KeyboardModifiers m,int vk,bool down=true,bool repeat=false){
    QKeyEvent e(down?QEvent::KeyPress:QEvent::KeyRelease,key,m,0,quint32(vk),0,QString(),repeat);
    QApplication::sendEvent(&d,&e);
   };
   const auto shiftB=record(Qt::Key_B,shift,vkB);
   const auto bang=record(Qt::Key_Exclam,shift,one);
   require(shiftB.valid()&&shiftB.modifiers==4&&shiftB.display=="Shift+B","Shift+letter");
   require(bang.valid()&&bang.vk==one&&bang.modifiers==4&&bang.display=="Shift+1","Shift+number row");
   const auto ctrlB=record(Qt::Key_B,ctrl,vkB);
   const auto ctrlShift=record(Qt::Key_Exclam,both,one);
   require(ctrlB.valid()&&ctrlB.modifiers==2&&ctrlB.display=="Ctrl+B","physical Ctrl");
   require(ctrlShift.valid()&&ctrlShift.modifiers==6&&ctrlShift.display=="Ctrl+Shift+1","combined chord");
   require(!record(Qt::Key_1,Qt::NoModifier,one).valid(),"plain digit");
   require(!record(Qt::Key_A,Qt::GroupSwitchModifier|ctrl,65).valid(),"group switch");
   require(!record(Qt::Key_Shift,shift,0x38).valid()&&!record(ctrlKey,ctrl,0x3b).valid(),"modifier-only");
   require(!record(Qt::Key_Shift,ctrl,one).valid(),"no fake digit on modifier");
   require(record(Qt::Key_F9,both,vkF).modifiers==6,"Ctrl+Shift+F9");
#ifdef Q_OS_MAC
   require(record(Qt::Key_B,Qt::ControlModifier,vkB).modifiers==8,"Command not physical Ctrl");
   require(record(Qt::Key_A,ctrl,0).valid(),"Mac virtual zero is A");
   require(record(Qt::Key_QuoteDbl,shift,0x13).display=="Shift+2","Italian Shift+2");
   require(record(Qt::Key_Ampersand,shift,0x16).display=="Shift+6","Mac 6 / 5");
#elif defined(Q_OS_WIN)
   require(!record(Qt::Key_B,Qt::MetaModifier,vkB).valid(),"do not reserve the Windows key");
   require(record(Qt::Key_QuoteDbl,shift,0x32).display=="Shift+2","Italian Shift+2");
#endif
   CaptureAntennaKey modal(nullptr,pos);
   auto *preview=modal.findChild<QLabel*>("comboPreview");
   require(preview!=nullptr,"preview label");
   send(modal,ctrlKey,Qt::NoModifier,0);
   require(preview->text().startsWith("Ctrl+")&&!modal.value.valid(),"Ctrl preview, no command");
   send(modal,Qt::Key_Shift,ctrl,0);
   require(preview->text().startsWith("Ctrl+Shift+")&&modal.result()!=QDialog::Accepted,"Ctrl+Shift waits");
   send(modal,Qt::Key_Exclam,both,one,true,true);
   require(!modal.value.valid(),"no repeats");
   send(modal,Qt::Key_Exclam,both,one);
   require(modal.result()==QDialog::Accepted && modal.value.sameKey(ctrlShift),"modal keyboard assignment");
   CaptureAntennaKey drop(nullptr,pos);
   send(drop,ctrlKey,Qt::NoModifier,0);
   send(drop,ctrlKey,Qt::NoModifier,0,false);
   send(drop,Qt::Key_B,Qt::NoModifier,vkB);
   require(!drop.value.valid(),"modifier release must not latch");
   send(drop,Qt::Key_Escape,Qt::NoModifier,0);
   require(drop.result()==QDialog::Rejected,"escape");
   CaptureAntennaKey picked(nullptr,pos);
   const auto buttons=picked.findChildren<QToolButton*>();
   require(buttons.size()==2,"modifier buttons");
   for(auto *button:buttons)button->click();
   send(picked,Qt::Key_1,Qt::NoModifier,one);
   require(picked.result()==QDialog::Accepted && picked.value.sameKey(ctrlShift)
        && picked.value.display==ctrlShift.display,"click and physical agree");
   AntennaKeyMap variants;variants.insert(pos,bang);variants.insert(txpos,ctrlShift);
   variants.insert(other,ctrlB);
   require(duplicateKey(variants,other,picked.value)==txpos.label(),"physical duplicate across rows");
   QSettings temp("combo.ini",QSettings::IniFormat);saveRouteKeys(temp,1,variants);
   const auto saved=loadRouteKeys(temp,1);
   require(saved.size()==3 && saved.value(pos).sameKey(bang) && saved.value(txpos).sameKey(ctrlShift)
        && saved.value(other).sameKey(ctrlB) && loadRouteKeys(temp,3).isEmpty(),"combos survive save by STN");
   std::cout<<"MODIFIERS PASS: Ctrl+B, Shift+B, Shift+1, Ctrl+Shift+1/F9, preview, release, toggle, duplicates, save"<<std::endl;
  }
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
  // /api/stations: the primary Flex snapshot is labelled 1 but belongs to
  // routed STN 3. STN 1 is UDP, even on the same pair of bands.
  const QByteArray raw=R"FIXTURE({
    "localStation":{"station":1,"identity":"STN1","online":true,"radios":[
      {"id":1,"valid":true,"rxKHz":3764,"rxAntenna":"80m BVG NW"},
      {"id":2,"valid":true,"rxKHz":1852,"rxAntenna":"160m V SE"}]},
    "routedStations":[
      {"station":1,"source":"UDP","device":"RUN","online":true,"radios":[
        {"id":1,"valid":true,"rxKHz":3500,"rxAntenna":"80m BVG NW"},
        {"id":2,"valid":true,"rxKHz":1809,"rxAntenna":"160m V SE"}]},
      {"station":3,"source":"FLEXRADIO","device":"FLEX-8600","online":true,"radios":[
        {"id":1,"valid":true,"rxKHz":3764,"rxAntenna":"80m V SE"},
        {"id":2,"valid":true,"rxKHz":1852,"rxAntenna":"160m V NW"}]},
      {"station":2,"source":"FLEXRADIO","device":"FLEX-8400","online":true,"radios":[
        {"id":1,"valid":true,"rxKHz":14200},{"id":2,"valid":false,"rxKHz":0}]}]
  })FIXTURE";
  const auto json=QJsonDocument::fromJson(raw).object();
  const auto frame=Toolbar::stationFrame(json);
  const auto a1=Toolbar::stationRadios(frame,1),a3=Toolbar::stationRadios(frame,3);
  const auto a2=Toolbar::stationRadios(frame,2);
  auto check=[](bool pass,const char *label){if(!pass)throw std::runtime_error(label);};
  check(frame.online.size()==3 && frame.duplicates.isEmpty(),"three independent routes");
  check(Toolbar::rxKHz(a1[0])==3500 && Toolbar::rxKHz(a1[1])==1809,"STN 1 UDP");
  check(Toolbar::rxKHz(a3[0])==3764 && Toolbar::rxKHz(a3[1])==1852,"STN 3 Flex");
  check(Toolbar::rxKHz(a2[0])==14200 && Toolbar::radioBand(a2[1])==0,"STN 2 R2 unavailable");
  check(Toolbar::radioBand(a1[0])==3500 && Toolbar::radioBand(a1[1])==1800,"80/160 band keys");
  check(a1[0].value("rxAntenna").toString()=="80m BVG NW" && a1[1].value("rxAntenna").toString()=="160m V SE" &&
        a3[0].value("rxAntenna").toString()=="80m V SE" && a3[1].value("rxAntenna").toString()=="160m V NW","independent antennas");
  const auto local=json.value("localStation").toObject();
  const auto routedRows=json.value("routedStations").toArray();
  auto udp=routedRows.at(0).toObject(),flex=routedRows.at(1).toObject();
  const auto secondary=routedRows.at(2).toObject();
  // Change STN 3 R1 (and the mirrored snapshot), then STN 1 R2.
  auto tuned=[](QJsonObject row,int index,int khz){
   auto radios=row.value("radios").toArray();
   auto channel=radios.at(index).toObject();
   channel.insert("rxKHz",khz);
   radios.replace(index,channel);
   row.insert("radios",radios);
   return row;
  };
  auto changedLocal=tuned(local,0,7100);
  flex=tuned(flex,0,7100);
  auto changed=Toolbar::stationFrame(QJsonObject{{"routedStations",QJsonArray{secondary,flex,udp}},{"localStation",changedLocal}});
  check(Toolbar::stationRadios(changed,1)==a1 && Toolbar::rxKHz(Toolbar::stationRadios(changed,3)[0])==7100,
        "STN 3 band change must not change STN 1");
  const auto changed3=Toolbar::stationRadios(changed,3);
  auto reverse=Toolbar::stationFrame(QJsonObject{{"routedStations",QJsonArray{flex,tuned(udp,1,21250),secondary}},{"localStation",changedLocal}});
  check(Toolbar::stationRadios(reverse,3)==changed3 && Toolbar::rxKHz(Toolbar::stationRadios(reverse,1)[1])==21250,
        "STN 1 band change must not change STN 3");
  const auto equalBands=Toolbar::stationFrame(QJsonObject{{"routedStations",QJsonArray{tuned(tuned(udp,0,3764),1,1852),routedRows.at(1).toObject()}}});
  check(Toolbar::stationRadios(equalBands,1)[1].value("rxAntenna").toString()=="160m V SE" &&
        Toolbar::stationRadios(equalBands,3)[1].value("rxAntenna").toString()=="160m V NW","same frequency, separate antennas");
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
  const auto routes=Toolbar::stationFrame(QJsonObject{{"routedStations",QJsonArray{flex,secondary}}});
  check(routes.problem(1)=="STN OFFLINE" && routes.problem(3).isEmpty(),"routes only, no fallback");
  auto mixed=json;
  mixed.insert("routedStations",QJsonArray{flex,secondary});
  check(Toolbar::stationFrame(mixed).problem(1)=="STN OFFLINE","no unassigned local station");
  mixed.insert("routedStations",QJsonArray{});
  check(Toolbar::stationFrame(mixed).problem(1)=="NO STN","empty routing is authoritative");
  auto offlineUdp=udp;
  offlineUdp.insert("online",false);
  mixed.insert("routedStations",QJsonArray{offlineUdp,flex});
  check(Toolbar::stationFrame(mixed).problem(1)=="STN OFFLINE","no local substitution on disconnect");
  mixed.insert("routedStations",QJsonArray{udp,flex,secondary,flex});
  const auto conflict=Toolbar::stationFrame(mixed);
  check(conflict.problem(3)=="STN CONFLICT" && Toolbar::stationRadios(conflict,3)[0].isEmpty() &&
        Toolbar::stationRadios(conflict,1)==a1,"duplicate routed id isolated");
  const auto compat=Toolbar::stationFrame(QJsonObject{{"local_station",local},{"routed_stations",routedRows}});
  check(Toolbar::stationRadios(compat,1)==a1 && Toolbar::stationRadios(compat,3)==a3,"legacy spellings");
  std::cout<<"STATION PASS: UDP 3500/1809, Flex 3764/1852 and 14200, isolated band changes, conflict/offline"<<std::endl;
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
#if defined(Q_OS_WIN) || defined(Q_OS_MAC)
   for(int mask:{2,4,6}){
    auto test=trial;test.modifiers=mask;test.display=RouteChord::prefix(mask)+"F9";
    AntennaKeyMap keys;keys.insert(pos,test);
    const auto problem=native.bind(keys);
    native.clear();
    std::cout<<"NATIVE "<<test.display.toStdString()
        <<(problem.isEmpty()?" REGISTERED/RELEASED":" UNAVAILABLE (OS or key in use)")<<std::endl;
   }
#endif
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
