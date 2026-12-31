// Included inside Toolbar. No binding retains a RouteButton* or an antenna id.
// Bindings are local preferences; permission to operate is never persisted.
 AntennaKeyMap routeKeys;
 QPushButton *keysToggle=nullptr;
 int keysStation=0;
 void readStationKeys(){
  keysStation=st->currentData().toInt();
  routeKeys=loadRouteKeys(settings,keysStation);
 }
 void loadStationKeys(){
  keysToggle->setChecked(false);
  nativeKeys.clear();
  readStationKeys();
 }
 bool editingKeys=false;
 NativeRouteKeys nativeKeys{[this](RouteSlot p){useRouteKey(p);}};
 std::array<std::array<QList<RouteButton*>,2>,2> demoButtons{};
 std::array<qint64,2> confirmedAt{{-1,-1}};
 const QList<RouteButton*> &routeRow(int r,int j)const{
  return live?buttons[r][j]:demoButtons[r][j];
 }
 RouteButton *currentKeyTarget(RouteSlot p)const{
  if(!p.valid()||closing||editingKeys||!isEnabled()||isHidden()||
     panels[p.radio]->isHidden()||QApplication::activeModalWidget()||
     QApplication::activePopupWidget())return nullptr;
  const auto &row=routeRow(p.radio,p.row);
  if(p.column>=row.size())return nullptr;
  auto *b=row.at(p.column);
  if(!b||!b->isEnabled()||b->isDown()||!b->isVisibleTo(this))return nullptr;
  if(!live)return b; // DEMO buttons only; this path has no network connection.
  const int r=p.radio;
  const auto &panel=shown[r];
  if(!armed||busy||pendingRadio>=0||stalePanel[r]||!panel.control||
     !liveRoutes[r]->isEnabled()||panel.sid!=st->currentData().toInt()||
     panel.lf<=0||radioBand(radiosNow[r])!=panel.lf||isTx(radiosNow[r])||
     confirmedAt[r]<0||clockLive.elapsed()-confirmedAt[r]>2400)return nullptr;
  return b;
 }
 void useRouteKey(RouteSlot p){
  if(!keysToggle->isChecked() || keysStation!=st->currentData().toInt() || !routeKeys.contains(p))return;
  // Synchronous click: no simulated input to the foreground program, no
  // second HTTP code path, no deferred retry on another band or after PTT.
  if(auto *b=currentKeyTarget(p)){
   b->click();
  }else if(!closing&&!editingKeys){
   keysToggle->setText(busy?"BUSY":"SKIP");
   QTimer::singleShot(480,this,[this](){keysToggle->setText("Keys");});
  }
 }
 void hookPosition(RouteButton *b,RouteSlot p){
  b->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(b,&QWidget::customContextMenuRequested,this,[this,p](const QPoint &){
   // A live refresh may replace this widget during the modal editor.
   QTimer::singleShot(0,this,[this,p]{editRouteKeys(p);});
  });
 }
 void syncKeys(){
  nativeKeys.clear();
  if(!keysToggle->isChecked()||closing||editingKeys)return;
  readStationKeys();
  auto fail=[this](const QString &message){
   keysToggle->setChecked(false);
   QMessageBox::information(this,"Antenna hotkeys",message);
  };
  if(live&&!armed){
   fail("MONITOR: enable LIVE antenna control first. Keys cannot arm LIVE control.");
   return;
  }
  bool hasPanel=false;
  for(auto p:routeKeys.keys())if(!panels[p.radio]->isHidden())hasPanel=true;
  if(!hasPanel){
   keysToggle->setChecked(false);
   if(routeKeys.isEmpty())editRouteKeys();
   else fail("No hotkeys for R1. Show both radios or assign a key to R1.");
   return;
  }
  const auto error=nativeKeys.bind(routeKeys,!panels[1]->isHidden());
  if(!error.isEmpty())fail(error);
 }
 void editRouteKeys(RouteSlot first={0,0,0}){
  if(editingKeys||closing)return;
  readStationKeys();
  const int sid=keysStation;
  editingKeys=true;
  nativeKeys.clear();
  // Suspend before recording. Rendering continues, but copy captions, not pointers.
  QMap<RouteSlot,QString> names;
  for(int r:{0,1})for(int j:{0,1}){
   const auto &row=routeRow(r,j);
   for(int i=0;i<row.size();++i)names.insert({r,j,i},row.at(i)->text());
  }
  RouteKeyEditor dialog(this,names,routeKeys,first);
  dialog.setWindowTitle(QString("STN %1 — Antenna hotkeys").arg(sid));
  while(dialog.exec()==QDialog::Accepted&&!closing){
   if(sid!=st->currentData().toInt() || keysStation!=sid){
    keysToggle->setChecked(false);
    break;
   }
   const auto error=nativeKeys.bind(dialog.draft);
   nativeKeys.clear();
   if(!error.isEmpty()){
    QMessageBox::warning(this,"Antenna hotkeys",error);
    continue;
   }
   routeKeys=dialog.draft;
   saveRouteKeys(settings,sid,routeKeys);
   if(settings.status()!=QSettings::NoError)
    QMessageBox::warning(this,"Antenna hotkeys","Could not save the assignments on this computer.");
   keysToggle->setChecked(false);
   break;
  }
  editingKeys=false;
  if(keysToggle->isChecked())syncKeys();
 }
